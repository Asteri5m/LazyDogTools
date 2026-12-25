/**
 * @file BatteryHelper.cpp
 * @brief 电量助手：设备监测、偏好配置、托盘图标与低电量提醒
 */

#include "BatteryHelper.h"
#include "BatteryMonitor.h"
#include "managers/TrayManager.h"
#include "utils/Constants.h"

#include <QClipboard>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QSqlError>
#include <QSqlQuery>
#include <QSvgRenderer>
#include <QSysInfo>
#include <QThread>
#include <algorithm>

namespace {

QString typeDisplayName(const QString &type)
{
    if (type == QLatin1String("mouse"))
        return QStringLiteral("鼠标");
    if (type == QLatin1String("keyboard"))
        return QStringLiteral("键盘");
    if (type == QLatin1String("headset"))
        return QStringLiteral("耳机");
    if (type == QLatin1String("gamepad"))
        return QStringLiteral("手柄");
    return QStringLiteral("外设");
}

bool deviceLess(const BatteryDeviceInfo &a, const BatteryDeviceInfo &b)
{
    if (a.online != b.online)
        return a.online;
    if (a.battery != b.battery) {
        if (a.battery < 0)
            return false;
        if (b.battery < 0)
            return true;
        return a.battery < b.battery;
    }
    return a.name.localeAwareCompare(b.name) < 0;
}

// 电量分级填充色：60% 及以上柔和浅绿，告警阈值及以上柔和浅黄，阈值以下柔和红
QColor trayFillColor(int level, int lowThreshold)
{
    if (level < 0)
        return QColor(154, 160, 166);
    if (level >= 60)
        return QColor("#42C98A");
    if (level >= lowThreshold)
        return QColor("#F2C14E");
    return QColor("#EE6A6A");
}

QString deviceIconPath(const QString &type)
{
    if (type == QLatin1String("mouse"))
        return QStringLiteral(":/ico/mouse.svg");
    if (type == QLatin1String("keyboard"))
        return QStringLiteral(":/ico/keyboard.svg");
    if (type == QLatin1String("headset"))
        return QStringLiteral(":/ico/headphone.svg");
    if (type == QLatin1String("gamepad"))
        return QStringLiteral(":/ico/gamepad.svg");
    return QStringLiteral(":/ico/battery.svg");
}

void drawDeviceIcon(QPainter &p, const QRectF &rect, const QString &type, const QColor &color)
{
    QFile file(deviceIconPath(type));
    if (!file.open(QIODevice::ReadOnly))
        return;

    QByteArray svg = file.readAll();
    svg.replace("currentColor", color.name().toUtf8());
    QSvgRenderer renderer(svg);
    if (renderer.isValid())
        renderer.render(&p, rect);
}

void drawCenteredText(QPainter &p, const QRectF &rect, const QString &text,
                      const QColor &color, qreal maxSize, bool bold = true)
{
    QFont font = p.font();
    font.setWeight(bold ? QFont::Bold : QFont::Normal);
    font.setPixelSize(qRound(maxSize));
    QFontMetricsF fm(font);
    const qreal width = fm.horizontalAdvance(text);
    if (width > rect.width() && width > 0.0) {
        const qreal scale = rect.width() / width;
        font.setPixelSize(qMax(6, qRound(maxSize * scale)));
    }
    p.setFont(font);

    const QFontMetricsF metrics(p.font());
    const QRectF bounds = metrics.boundingRect(text);
    const QPointF origin(rect.center().x() - bounds.center().x(),
                         rect.center().y() - bounds.center().y());
    QPainterPath path;
    path.addText(origin, p.font(), text);

    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
}

} // namespace

BatteryHelper::BatteryHelper(QObject *parent)
    : ToolModel(parent)
{
    initDefaults();
    initializeDatabase();

    qRegisterMetaType<QVariantList>("QVariantList");

    mThread = new QThread;
    mMonitor = new BatteryMonitor;
    mMonitor->moveToThread(mThread);
    connect(mMonitor, &BatteryMonitor::scanned, this, &BatteryHelper::onDevicesScanned);
    connect(mMonitor, &BatteryMonitor::diagnosticFinished,
            this, &BatteryHelper::onDiagnosticFinished);
    mThread->start();
}

BatteryHelper::~BatteryHelper()
{
    if (mThread && mThread->isRunning()) {
        QMetaObject::invokeMethod(mMonitor, "stop", Qt::BlockingQueuedConnection);
        mThread->quit();
        mThread->wait();
    }
    delete mMonitor;
    delete mThread;

    const QString connectionName = mdb.connectionName();
    if (mdb.isOpen())
        mdb.close();
    mdb = QSqlDatabase();
    if (!connectionName.isEmpty())
        QSqlDatabase::removeDatabase(connectionName);
}

void BatteryHelper::initDefaults()
{
    mDefaults = {
        { QStringLiteral("显示方式"), QStringLiteral("卡片") },
        { QStringLiteral("托盘图标"), QStringLiteral("true") },
        { QStringLiteral("悬浮窗"), QStringLiteral("false") },
        { QStringLiteral("低电量提醒"), QStringLiteral("true") },
        { QStringLiteral("低电量阈值"), QStringLiteral("20") },
        { QStringLiteral("托盘显示方式"), QStringLiteral("独立托盘·单个") },
        { QStringLiteral("托盘电量来源"), QStringLiteral("电量最低设备") },
        { QStringLiteral("托盘显示风格"), QStringLiteral("圆形数字") },
        { QStringLiteral("悬浮窗位置"), QStringLiteral("右上") },
        { QStringLiteral("悬浮窗显示层级"), QStringLiteral("置顶") },
        { QStringLiteral("悬浮窗点击穿透"), QStringLiteral("false") },
        { QStringLiteral("悬浮窗透明度"), QStringLiteral("100") },
        { QStringLiteral("悬浮窗背景透明度"), QStringLiteral("70") },
        { QStringLiteral("悬浮窗字体"), QStringLiteral("默认") },
        { QStringLiteral("悬浮窗字号"), QStringLiteral("13") },
        { QStringLiteral("悬浮窗显示设备"), QStringLiteral("全部设备") }
    };
}

bool BatteryHelper::initializeDatabase()
{
    QDir dir(DIR_DB);
    if (!dir.exists())
        dir.mkpath(".");

    const QString dbName = QStringLiteral(DB_BATTERYHELPER);
    if (QSqlDatabase::contains(dbName)) {
        mdb = QSqlDatabase::database(dbName);
    } else {
        mdb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), dbName);
        mdb.setDatabaseName(dir.filePath(dbName));
    }

    if (!mdb.open()) {
        qCritical() << "电量助手数据库打开失败:" << mdb.lastError().text();
        return false;
    }

    QSqlQuery query(mdb);
    if (!query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS config ("
                                   "key TEXT PRIMARY KEY,"
                                   "value TEXT)"))) {
        qCritical() << "创建配置表失败:" << query.lastError().text();
        return false;
    }
    if (!query.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS device_config ("
                                   "device_id TEXT NOT NULL,"
                                   "key TEXT NOT NULL,"
                                   "value TEXT,"
                                   "PRIMARY KEY (device_id, key))"))) {
        qCritical() << "创建设备配置表失败:" << query.lastError().text();
        return false;
    }

    for (auto it = mDefaults.constBegin(); it != mDefaults.constEnd(); ++it) {
        QSqlQuery insert(mdb);
        insert.prepare(QStringLiteral("INSERT OR IGNORE INTO config (key, value) "
                                      "VALUES (:key, :value)"));
        insert.bindValue(QStringLiteral(":key"), it.key());
        insert.bindValue(QStringLiteral(":value"), it.value());
        if (!insert.exec())
            qWarning() << "写入默认配置失败:" << it.key() << insert.lastError().text();
    }
    return true;
}

void BatteryHelper::showWindow()
{
    emit showWindowRequested();
}

void BatteryHelper::activate()
{
    if (mActive)
        return;

    mActive = true;
    TrayManager::instance().setAuxiliaryAction([this]() { showWindow(); });
    QMetaObject::invokeMethod(mMonitor, "start", Qt::QueuedConnection);
    updateTray();
    emit activeChanged();
    qInfo() << "电量助手后台监测已启动";
}

void BatteryHelper::deactivate()
{
    const bool wasActive = mActive;
    mActive = false;
    if (wasActive) {
        QMetaObject::invokeMethod(mMonitor, "stop", Qt::QueuedConnection);
        qInfo() << "电量助手后台监测已停止";
    }
    restoreTray();
    mNotifiedLow.clear();
    if (wasActive)
        emit activeChanged();
    // 停用工具时关闭已打开的电量助手窗口
    emit hideWindowRequested();
}

// ============ 偏好配置 ============

QString BatteryHelper::queryConfig(const QString &key) const
{
    const QString fallback = mDefaults.value(key);
    if (!mdb.isOpen())
        return fallback;

    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT value FROM config WHERE key = :key"));
    query.bindValue(QStringLiteral(":key"), key);
    if (!query.exec()) {
        qWarning() << "读取配置失败:" << key << query.lastError().text();
        return fallback;
    }
    if (!query.next())
        return fallback;
    return query.value(0).toString();
}

void BatteryHelper::setConfig(const QString &key, const QString &value)
{
    if (mdb.isOpen()) {
        QSqlQuery query(mdb);
        query.prepare(QStringLiteral("INSERT OR REPLACE INTO config (key, value) "
                                     "VALUES (:key, :value)"));
        query.bindValue(QStringLiteral(":key"), key);
        query.bindValue(QStringLiteral(":value"), value);
        if (!query.exec())
            qCritical() << "保存配置失败:" << key << query.lastError().text();
    }

    emit configChanged(key, value);

    if (key == QStringLiteral("低电量阈值") || key == QStringLiteral("低电量提醒"))
        checkLowBattery();
    updateTray();
}

// ============ 设备列表 ============

QString BatteryHelper::displayName(const BatteryDeviceInfo &device) const
{
    const QString custom = deviceConfig(device.id, QStringLiteral("name"), QString());
    return custom.trimmed().isEmpty() ? device.name : custom.trimmed();
}

QString BatteryHelper::resolvedType(const BatteryDeviceInfo &device) const
{
    const QString typeOverride = deviceConfig(device.id, QStringLiteral("type"), QString());
    return typeOverride.isEmpty() ? device.type : typeOverride;
}

int BatteryHelper::effectiveLowThreshold(const BatteryDeviceInfo &device) const
{
    int threshold = queryConfig(QStringLiteral("低电量阈值")).toInt();
    if (threshold <= 0)
        threshold = 20;

    const QString overrideValue = deviceConfig(device.id, QStringLiteral("lowThreshold"), QString());
    if (!overrideValue.isEmpty()) {
        bool ok = false;
        const int value = overrideValue.toInt(&ok);
        if (ok && value > 0)
            threshold = value;
    }
    return threshold;
}

QVariantMap BatteryHelper::deviceToMap(const BatteryDeviceInfo &device) const
{
    const QString type = resolvedType(device);

    QVariantMap map;
    map.insert(QStringLiteral("id"), device.id);
    map.insert(QStringLiteral("name"), displayName(device));
    map.insert(QStringLiteral("rawName"), device.name);
    map.insert(QStringLiteral("type"), type);
    map.insert(QStringLiteral("typeName"), typeDisplayName(type));
    map.insert(QStringLiteral("connection"), device.connection);
    map.insert(QStringLiteral("battery"), device.battery);
    map.insert(QStringLiteral("online"), device.online);
    map.insert(QStringLiteral("unadapted"), device.unadapted);
    map.insert(QStringLiteral("state"), device.unadapted
               ? QStringLiteral("unadapted")
               : device.online ? QStringLiteral("online") : QStringLiteral("offline"));
    map.insert(QStringLiteral("vidpid"), device.vidpid);
    map.insert(QStringLiteral("path"), device.path);
    map.insert(QStringLiteral("visible"),
               deviceConfig(device.id, QStringLiteral("visible"), QStringLiteral("true")) == QLatin1String("true"));
    map.insert(QStringLiteral("floatVisible"),
               deviceConfig(device.id, QStringLiteral("floatVisible"), QStringLiteral("true")) == QLatin1String("true"));
    return map;
}

QVariantList BatteryHelper::devices() const
{
    QList<BatteryDeviceInfo> sorted = mDevices;
    std::sort(sorted.begin(), sorted.end(), deviceLess);

    QVariantList list;
    for (const BatteryDeviceInfo &device : sorted)
        list.append(QVariant::fromValue(deviceToMap(device)));
    return list;
}

QVariantList BatteryHelper::floatingDevices() const
{
    const bool listVisibleOnly = queryConfig(QStringLiteral("悬浮窗显示设备")) == QStringLiteral("仅已勾选设备");

    QList<BatteryDeviceInfo> sorted = mDevices;
    std::sort(sorted.begin(), sorted.end(), deviceLess);

    QVariantList list;
    for (const BatteryDeviceInfo &device : sorted) {
        if (!device.online)
            continue;
        if (deviceConfig(device.id, QStringLiteral("visible"), QStringLiteral("true")) != QLatin1String("true"))
            continue;
        if (listVisibleOnly
                && deviceConfig(device.id, QStringLiteral("floatVisible"), QStringLiteral("true")) != QLatin1String("true"))
            continue;
        list.append(QVariant::fromValue(deviceToMap(device)));
    }
    return list;
}

int BatteryHelper::deviceCount() const
{
    return mDevices.length();
}

QVariantMap BatteryHelper::device(int index) const
{
    QList<BatteryDeviceInfo> sorted = mDevices;
    std::sort(sorted.begin(), sorted.end(), deviceLess);
    if (index < 0 || index >= sorted.length())
        return QVariantMap();
    return deviceToMap(sorted.at(index));
}

QVariantMap BatteryHelper::deviceData(const QString &id) const
{
    for (const BatteryDeviceInfo &device : mDevices) {
        if (device.id == id)
            return deviceToMap(device);
    }
    return QVariantMap();
}

QStringList BatteryHelper::deviceNames() const
{
    QStringList names;
    const QVariantList list = devices();
    for (const QVariant &value : list) {
        const QVariantMap map = value.toMap();
        names.append(map.value(QStringLiteral("name")).toString());
    }
    return names;
}

QString BatteryHelper::deviceIdByName(const QString &name) const
{
    const QVariantList list = devices();
    for (const QVariant &value : list) {
        const QVariantMap map = value.toMap();
        if (map.value(QStringLiteral("name")).toString() == name)
            return map.value(QStringLiteral("id")).toString();
    }
    return QString();
}

QVariantMap BatteryHelper::supportedDevices() const
{
    static const QVariantMap catalog = []() -> QVariantMap {
        QFile file(QStringLiteral(":/BatteryHelper/BatterySupportedDevices.json"));
        if (!file.open(QIODevice::ReadOnly))
            return QVariantMap();
        const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
        return document.isObject() ? document.object().toVariantMap() : QVariantMap();
    }();
    return catalog;
}

// ============ 设备级配置 ============

QString BatteryHelper::deviceConfig(const QString &id, const QString &key,
                                    const QString &defaultValue) const
{
    if (id.isEmpty() || !mdb.isOpen())
        return defaultValue;

    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT value FROM device_config "
                                 "WHERE device_id = :id AND key = :key"));
    query.bindValue(QStringLiteral(":id"), id);
    query.bindValue(QStringLiteral(":key"), key);
    if (!query.exec()) {
        qWarning() << "读取设备配置失败:" << id << key << query.lastError().text();
        return defaultValue;
    }
    if (!query.next())
        return defaultValue;
    return query.value(0).toString();
}

void BatteryHelper::setDeviceConfig(const QString &id, const QString &key, const QString &value)
{
    if (id.isEmpty())
        return;
    if (mdb.isOpen()) {
        QSqlQuery query(mdb);
        query.prepare(QStringLiteral("INSERT OR REPLACE INTO device_config "
                                     "(device_id, key, value) "
                                     "VALUES (:id, :key, :value)"));
        query.bindValue(QStringLiteral(":id"), id);
        query.bindValue(QStringLiteral(":key"), key);
        query.bindValue(QStringLiteral(":value"), value);
        if (!query.exec())
            qCritical() << "保存设备配置失败:" << id << key << query.lastError().text();
    }

    emit devicesChanged();
    updateTray();
    if (key == QLatin1String("lowThreshold"))
        checkLowBattery();
}

QStringList BatteryHelper::availableFonts() const
{
    QStringList result;
    result.append(QStringLiteral("默认"));
    const QStringList families = QFontDatabase::families();
    for (const QString &family : families) {
        if (!family.isEmpty() && family != QStringLiteral("默认"))
            result.append(family);
    }
    return result;
}

void BatteryHelper::refresh()
{
    if (!mActive)
        return;
    QMetaObject::invokeMethod(mMonitor, "poll", Qt::QueuedConnection);
}

// ============ 诊断导出 ============

void BatteryHelper::exportDiagnostic(const QString &deviceId)
{
    if (mDiagnosticPending || mFeedbackDiagActive || deviceId.isEmpty())
        return;
    mDiagnosticPending = true;
    QMetaObject::invokeMethod(mMonitor, "diagnose", Qt::QueuedConnection,
                              Q_ARG(QString, deviceId));
}

void BatteryHelper::collectDiagnostics(const QStringList &deviceIds)
{
    if (mFeedbackDiagActive || mDiagnosticPending) {
        emit feedbackDiagnosticsReady(false, QVariantList(),
                                      QStringLiteral("正在采集诊断数据，请稍候"));
        return;
    }
    QStringList ids;
    for (const QString &id : deviceIds) {
        if (!id.isEmpty() && !ids.contains(id))
            ids.append(id);
    }
    if (ids.isEmpty()) {
        emit feedbackDiagnosticsReady(true, QVariantList(), QString());
        return;
    }
    mFeedbackDiagActive = true;
    mFeedbackDiagQueue = ids;
    mFeedbackDiagItems.clear();
    startNextFeedbackDiagnostic();
}

void BatteryHelper::collectAllDiagnostics()
{
    if (mFeedbackDiagActive || mDiagnosticPending) {
        emit feedbackDiagnosticsReady(false, QVariantList(),
                                      QStringLiteral("正在采集诊断数据，请稍候"));
        return;
    }
    mFeedbackDiagActive = true;
    mFeedbackDiagQueue.clear();
    mFeedbackDiagItems.clear();
    mDiagnosticPending = true;
    QMetaObject::invokeMethod(mMonitor, "diagnose", Qt::QueuedConnection,
                              Q_ARG(QString, QStringLiteral("__all__")));
}

void BatteryHelper::startNextFeedbackDiagnostic()
{
    if (mFeedbackDiagQueue.isEmpty()) {
        mFeedbackDiagActive = false;
        const QVariantList items = mFeedbackDiagItems;
        mFeedbackDiagItems.clear();
        emit feedbackDiagnosticsReady(true, items, QString());
        return;
    }
    const QString id = mFeedbackDiagQueue.takeFirst();
    mDiagnosticPending = true;
    QMetaObject::invokeMethod(mMonitor, "diagnose", Qt::QueuedConnection,
                              Q_ARG(QString, id));
}

void BatteryHelper::onDiagnosticFinished(const QString &deviceId, const QString &text)
{
    mDiagnosticPending = false;

    const QDateTime now = QDateTime::currentDateTime();
    QString body = text;
    if (body.startsWith(QStringLiteral("v|2\n")))
        body = body.mid(4);
    const QString content = QStringLiteral("v|2\nat|%1\napp|%2\nos|%3\n")
            .arg(now.toString(Qt::ISODate),
                 QStringLiteral(CURRENT_VERSION),
                 QSysInfo::prettyProductName())
            + body;

    if (mFeedbackDiagActive) {
        if (deviceId == QLatin1String("__all__")) {
            QVariantMap item;
            item.insert(QStringLiteral("id"), deviceId);
            item.insert(QStringLiteral("name"), QStringLiteral("全部设备"));
            item.insert(QStringLiteral("content"), content);
            mFeedbackDiagItems.append(item);
            mFeedbackDiagActive = false;
            mFeedbackDiagQueue.clear();
            const QVariantList items = mFeedbackDiagItems;
            mFeedbackDiagItems.clear();
            emit feedbackDiagnosticsReady(true, items, QString());
            return;
        }
        const QVariantMap device = deviceData(deviceId);
        QString name = device.value(QStringLiteral("name")).toString();
        if (name.isEmpty())
            name = deviceId;
        QVariantMap item;
        item.insert(QStringLiteral("id"), deviceId);
        item.insert(QStringLiteral("name"), name);
        item.insert(QStringLiteral("content"), content);
        mFeedbackDiagItems.append(item);
        startNextFeedbackDiagnostic();
        return;
    }

    // 直接复制到粘贴板，不再写入文件
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard) {
        emit diagnosticExported(false, QString(), QStringLiteral("无法访问粘贴板"));
        return;
    }
    clipboard->setText(content);
    emit diagnosticExported(true, QString(),
                            QStringLiteral("数据已复制至粘贴板，可到关于页面中反馈问题"));
}

// ============ 扫描结果处理 ============

void BatteryHelper::onDevicesScanned(const QVariantList &list)
{
    if (!mActive)
        return;

    QSet<QString> seen;
    for (const QVariant &value : list) {
        const QVariantMap map = value.toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        seen.insert(id);

        BatteryDeviceInfo *device = nullptr;
        for (BatteryDeviceInfo &item : mDevices) {
            if (item.id == id) {
                device = &item;
                break;
            }
        }
        if (!device) {
            BatteryDeviceInfo info;
            info.id = id;
            mDevices.append(info);
            device = &mDevices.last();
        }

        device->name = map.value(QStringLiteral("name")).toString();
        device->type = map.value(QStringLiteral("type")).toString();
        device->connection = map.value(QStringLiteral("connection")).toString();
        device->vidpid = map.value(QStringLiteral("vidpid")).toString();
        device->path = map.value(QStringLiteral("path")).toString();
        device->battery = map.value(QStringLiteral("battery"), -1).toInt();
        device->online = map.value(QStringLiteral("online"), true).toBool();
        device->unadapted = map.value(QStringLiteral("unadapted"), false).toBool();
    }

    for (BatteryDeviceInfo &device : mDevices) {
        if (!seen.contains(device.id))
            device.online = false;
    }

    emit devicesChanged();
    updateTray();
    checkLowBattery();
}

// ============ 托盘与低电量提醒 ============

const BatteryDeviceInfo *BatteryHelper::pickTrayDevice() const
{
    if (mDevices.isEmpty())
        return nullptr;

    auto findOnline = [this](const QString &id) -> const BatteryDeviceInfo * {
        if (id.isEmpty())
            return nullptr;
        for (const BatteryDeviceInfo &device : mDevices) {
            if (device.id == id && device.online)
                return &device;
        }
        return nullptr;
    };

    const QString source = queryConfig(QStringLiteral("托盘电量来源"));
    if (source != QStringLiteral("电量最低设备")) {
        if (const BatteryDeviceInfo *fixed = findOnline(source))
            return fixed;
    }

    const BatteryDeviceInfo *lowest = nullptr;
    const BatteryDeviceInfo *firstOnline = nullptr;
    for (const BatteryDeviceInfo &device : mDevices) {
        if (!device.online)
            continue;
        if (!firstOnline)
            firstOnline = &device;
        if (device.battery < 0)
            continue;
        if (!lowest || device.battery < lowest->battery)
            lowest = &device;
    }
    return lowest ? lowest : firstOnline;
}

void BatteryHelper::restoreTray()
{
    TrayManager &tray = TrayManager::instance();
    tray.setMainIcon(QIcon(), QStringLiteral("LazyDogTools"));
    tray.hideAuxiliaryIcon();
}

void BatteryHelper::updateTray()
{
    if (!mActive) {
        restoreTray();
        return;
    }

    TrayManager &tray = TrayManager::instance();
    if (queryConfig(QStringLiteral("托盘图标")) != QStringLiteral("true")) {
        restoreTray();
        return;
    }

    const QString style = queryConfig(QStringLiteral("托盘显示风格"));
    const QString mode = queryConfig(QStringLiteral("托盘显示方式"));

    // 独立托盘·多个：每个在线且开启显示开关的设备各显示一个独立托盘图标
    if (mode == QStringLiteral("独立托盘·多个")) {
        QList<AuxiliaryTrayItem> items;
        for (const BatteryDeviceInfo &device : mDevices) {
            if (!device.online)
                continue;
            if (deviceConfig(device.id, QStringLiteral("trayMultipleVisible"), QStringLiteral("true"))
                    != QLatin1String("true"))
                continue;

            const QString batteryText = device.battery >= 0 ? QString::number(device.battery)
                                                            : QStringLiteral("--");
            AuxiliaryTrayItem item;
            item.icon = renderTrayIcon(style, device.battery, resolvedType(device),
                                       effectiveLowThreshold(device));
            item.tooltip = QStringLiteral("%1 %2%").arg(displayName(device), batteryText);
            items.append(item);
        }
        tray.setMainIcon(QIcon(), QStringLiteral("LazyDogTools"));
        tray.setAuxiliaryIcons(items);
        return;
    }

    const BatteryDeviceInfo *target = pickTrayDevice();
    if (!target) {
        restoreTray();
        return;
    }

    const QIcon icon = renderTrayIcon(style, target->battery, resolvedType(*target),
                                      effectiveLowThreshold(*target));
    const QString batteryText = target->battery >= 0 ? QString::number(target->battery)
                                                     : QStringLiteral("--");
    const QString tip = QStringLiteral("%1 %2%").arg(displayName(*target), batteryText);

    if (mode == QStringLiteral("独立托盘·单个")) {
        tray.setMainIcon(QIcon(), QStringLiteral("LazyDogTools"));
        tray.showAuxiliaryIcon(icon, tip);
    } else {
        // 替换主程序：保留软件名作为第一行提示
        tray.setMainIcon(icon, QStringLiteral("LazyDogTools\n%1").arg(tip));
        tray.hideAuxiliaryIcon();
    }
}

void BatteryHelper::checkLowBattery()
{
    if (!mActive || queryConfig(QStringLiteral("低电量提醒")) != QStringLiteral("true")) {
        mNotifiedLow.clear();
        return;
    }

    for (const BatteryDeviceInfo &device : mDevices) {
        const int threshold = effectiveLowThreshold(device);

        const bool low = device.online && device.battery >= 0 && device.battery <= threshold;
        const bool notified = mNotifiedLow.contains(device.id);

        if (low && !notified) {
            mNotifiedLow.insert(device.id);
            TrayManager::instance().showMessage(
                        QStringLiteral("外设低电量"),
                        QStringLiteral("%1 电量仅剩 %2%，请及时充电。")
                        .arg(displayName(device)).arg(device.battery));
        } else if (!low && notified) {
            mNotifiedLow.remove(device.id);
        }
    }
}

QIcon BatteryHelper::renderTrayIcon(const QString &style, int battery,
                                    const QString &type, int lowThreshold)
{
    const QColor color = trayFillColor(battery, lowThreshold);
    const QString cacheKey = QStringLiteral("%1|%2|%3|%4")
            .arg(style).arg(battery).arg(type).arg(color.name());
    const auto cached = mTrayIconCache.constFind(cacheKey);
    if (cached != mTrayIconCache.constEnd())
        return cached.value();

    QIcon icon;
    const QList<int> sizes = { 16, 20, 24, 32, 40, 48, 64 };
    const QString text = battery >= 0 ? QString::number(battery) : QStringLiteral("--");
    const QColor ink("#111827");
    const qreal ratio = battery >= 0 ? qBound(0.0, battery / 100.0, 1.0) : 0.0;
    const QColor trackColor(128, 128, 128, 120);

    QString normalized = style;
    if (normalized != QStringLiteral("圆形数字") && normalized != QStringLiteral("圆角数字")
            && normalized != QStringLiteral("纯数字") && normalized != QStringLiteral("设备+数字")
            && normalized != QStringLiteral("底部电量条") && normalized != QStringLiteral("环形电量条")) {
        normalized = QStringLiteral("圆形数字");
    }

    for (int size : sizes) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);

        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.scale(size / 64.0, size / 64.0);

        if (normalized == "圆形数字" || normalized == "圆角数字") {
            const QRectF shape(2, 2, 60, 60);
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            if (normalized == "圆形数字")
                painter.drawEllipse(shape);
            else
                painter.drawRoundedRect(shape, 9, 9);
            drawCenteredText(painter, shape, text, ink, 44, false);
        } else if (normalized == "纯数字") {
            drawCenteredText(painter, QRectF(0, 0, 64, 64), text, color, 54);
        } else if (normalized == "设备+数字") {
            drawDeviceIcon(painter, QRectF(12, 0, 40, 40), type, color);
            const QRectF pill(2, 40, 60, 24);
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawRoundedRect(pill, 7, 7);
            drawCenteredText(painter, pill, text, ink, battery >= 100 ? 19 : 22);
        } else if (normalized == "底部电量条") {
            // icon 占满上方，电量条贴底
            drawDeviceIcon(painter, QRectF(8, 0, 48, 48), type, color);
            const QRectF bar(2, 50, 60, 12);
            painter.setPen(Qt::NoPen);
            painter.setBrush(trackColor);
            painter.drawRoundedRect(bar, 6, 6);
            if (ratio > 0.0) {
                const qreal width = bar.width() * ratio;
                const qreal radius = qMin(6.0, width / 2.0);
                painter.setBrush(color);
                painter.drawRoundedRect(QRectF(bar.left(), bar.top(), width, bar.height()),
                                        radius, radius);
            }
        } else {
            // 环形电量条
            const qreal radius = 27.0;
            const qreal penWidth = 8.0;
            const QRectF ring(32.0 - radius, 32.0 - radius, radius * 2, radius * 2);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(trackColor, penWidth, Qt::SolidLine, Qt::RoundCap));
            painter.drawArc(ring, 0, 360 * 16);
            if (ratio > 0.0) {
                painter.setPen(QPen(color, penWidth, Qt::SolidLine, Qt::RoundCap));
                painter.drawArc(ring, 90 * 16, -qRound(360 * 16 * ratio));
            }
            drawDeviceIcon(painter, QRectF(13, 13, 38, 38), type, color);
        }

        painter.end();
        icon.addPixmap(pixmap);
    }

    if (mTrayIconCache.size() >= 256)
        mTrayIconCache.clear();
    mTrayIconCache.insert(cacheKey, icon);
    return icon;
}
