/**
 * @file Settings.cpp
 * @author Asteri5m
 * @date 2025-02-07 20:23:46
 * @brief 全局设置
 */

#include "Settings.h"
#include "LogHandler.h"
#include "utils/Custom.h"
#include "utils/UAC.h"
#include "TrayManager.h"
#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QWindow>
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonParseError>
#include <QCryptographicHash>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QProcess>
#include <QTimer>
#include <QDirIterator>
#include <QFileInfo>
#include <QDateTime>

namespace {

QString appDirPath()
{
    return QCoreApplication::applicationDirPath();
}

QString updateDirPath()
{
    return QDir(appDirPath()).absoluteFilePath(UPDATE_DIR);
}

// GitHub 国内加速镜像前缀（可在 Constants.h 增删）
QStringList updateAcceleratorPrefixes()
{
    return QStringLiteral(UPDATE_ACCELERATOR_PREFIXES).split(QLatin1Char('|'), Qt::SkipEmptyParts);
}

// 是否为 GitHub 域名链接（仅这些链接需要展开加速源）
bool isGitHubUrl(const QString &url)
{
    const QString host = QUrl(url).host().toLower();
    return host == QLatin1String("github.com")
            || host == QLatin1String("codeload.github.com")
            || host == QLatin1String("githubusercontent.com")
            || host.endsWith(QLatin1String(".githubusercontent.com"));
}

// 将原始链接列表展开为「各加速源 + 原始地址」的候选列表，保留原顺序并去重；
// 非 GitHub 地址（后续自建 MinIO 等）保持原样
QStringList expandMirrorUrls(const QStringList &urls)
{
    const QStringList prefixes = updateAcceleratorPrefixes();
    QStringList expanded;
    for (const QString &url : urls) {
        if (isGitHubUrl(url)) {
            for (const QString &prefix : prefixes) {
                const QString accelerated = prefix + url;
                if (!expanded.contains(accelerated))
                    expanded.append(accelerated);
            }
        }
        if (!expanded.contains(url))
            expanded.append(url);
    }
    return expanded;
}

QStringList updateManifestCandidateUrls()
{
    return expandMirrorUrls(QStringList{
        QStringLiteral(UPDATE_MANIFEST_URL)
    });
}

// 下载源显示名称：GitHub、加速源主机名、自建源主机名
QString sourceDisplayName(const QString &url)
{
    const QString host = QUrl(url).host().toLower();
    if (host.contains(QLatin1String("github")))
        return QStringLiteral("GitHub");
    const QStringList prefixes = updateAcceleratorPrefixes();
    for (const QString &prefix : prefixes) {
        if (url.startsWith(prefix, Qt::CaseInsensitive))
            return QStringLiteral("加速源 %1").arg(host);
    }
    return host.isEmpty() ? url : host;
}

// 解析 206 响应的 Content-Range 起始字节，用于校验断点续传偏移
bool contentRangeStart(QNetworkReply *reply, qint64 &start)
{
    const QByteArray header = reply->rawHeader("Content-Range").trimmed();
    if (!header.startsWith("bytes "))
        return false;
    const QByteArray range = header.mid(6).trimmed();
    const int dash = range.indexOf('-');
    if (dash <= 0)
        return false;
    bool ok = false;
    const qint64 value = range.left(dash).toLongLong(&ok);
    if (ok)
        start = value;
    return ok;
}

QString dataDirPath()
{
    return QDir(appDirPath()).absoluteFilePath(DIR_DB);
}

int parseVersionPart(const QString &part)
{
    // 仅取前导数字，兼容 0.0.6.Beta / 0.0.6-beta 等写法
    int end = 0;
    while (end < part.size() && part.at(end).isDigit())
        ++end;
    return part.left(end).toInt();
}

// 从热键配置键（hotkey:<工具名>:<热键名>）中提取工具名
QString hotkeyToolName(const QString &key)
{
    if (!key.startsWith(QLatin1String("hotkey:")))
        return QString();
    const QString rest = key.mid(7);
    const int colon = rest.indexOf(QLatin1Char(':'));
    return colon > 0 ? rest.left(colon) : QString();
}

// 将更新包中可能存在的顶层/多层目录拍平到 update/ 根目录，
// 保证 update/LazyDogTools.exe 位于根层，供后续覆盖安装使用
void flattenUpdateDir(const QString &updateDir)
{
    QDir root(updateDir);
    const QString targetExe = root.absoluteFilePath(APPLICATION_NAME);

    for (int guard = 0; guard < 4 && !QFile::exists(targetExe); ++guard) {
        QDirIterator it(updateDir, QStringList{APPLICATION_NAME}, QDir::Files,
                        QDirIterator::Subdirectories);
        QString exeDir;
        while (it.hasNext()) {
            it.next();
            const QString dir = it.fileInfo().absolutePath();
            if (exeDir.isEmpty() || dir.size() < exeDir.size())
                exeDir = dir;
        }
        if (exeDir.isEmpty() || exeDir == root.absolutePath())
            break;

        const QString rel = root.relativeFilePath(exeDir);
        const QString first = rel.section(QLatin1Char('/'), 0, 0);
        if (first.isEmpty() || first == QLatin1String(".") || first.startsWith(QLatin1String("..")))
            break;

        const QString sourceDir = root.absoluteFilePath(first);
        if (!Settings::copyDirectory(sourceDir, root.absolutePath()))
            break;
        QDir(sourceDir).removeRecursively();
    }
}

} // namespace

Settings::Settings(QObject *parent)
    : ToolModel{ parent }
    , mHotkeyManager{new HotkeyManager(this)}
    , mdbDir(QDir(DIR_DB))
    , mdbName(DB_SETTINGS)
    , mConfig(new Config)
    , mHotkeyMap(new HotkeyMap)
    , mHotkeyIdMap(new HotkeyIdMap)
    , mNetworkManager(new QNetworkAccessManager(this))
    , mUpdateTimer(new QTimer(this))
{
    initializeDatabase();

    // 安装全局的事件过滤器
    qApp->installNativeEventFilter(mHotkeyManager);

    // 连接热键按下信号
    connect(mHotkeyManager, SIGNAL(hotkeyPressed(int)), this, SLOT(onHotkeyPressed(int)));

    // 默认配置
    mConfig->insert("开机自启动",    "true");
    mConfig->insert("管理员模式启动", "false");
    mConfig->insert("自动更新",      "true");
    mConfig->insert("自动下载",      "false");
    mConfig->insert("检测间隔",      "0");
    mConfig->insert("日志等级",      "信息");
    mConfig->insert("日志轮转方式",  "日期");
    mConfig->insert("日志轮转大小",  "5");
    mConfig->insert("日志轮转数量",  "30");

    for (auto it = mConfig->begin(); it != mConfig->end(); ++it)
    {
        (*mConfig)[it.key()] = loadConfigFromDB(it.key(),it.value());
    }

    if (parent == nullptr) return;

    // 日志等级
    LogHandler::instance().setLogLevel(LogHandler::logLevelFromString((*mConfig)["日志等级"]));

    // 日志轮转配置
    LogHandler::instance().setRotateMode((*mConfig)["日志轮转方式"] == "大小" ? SizeRotate : DateRotate);
    LogHandler::instance().setMaxSizeMB((*mConfig)["日志轮转大小"].toInt());
    LogHandler::instance().setMaxBackupCount((*mConfig)["日志轮转数量"].toInt());

    // 配置加载完成后，按正确模式执行一次轮转（构造函数仅打开了文件，未轮转）
    LogHandler::instance().rotateLogs();
    LogHandler::instance().clearBuffer();

    // 初始化定时检测更新
    connect(mUpdateTimer, &QTimer::timeout, this, &Settings::autoCheckForUpdates);
    applyUpdateTimer();

    // 检测是否有上次未安装的更新（重启后自动提示安装）
    checkPendingUpdate();

    // 注册开机自启（调试版跳过：提权重启的进程没有 Qt Creator 提供的 Qt 路径，会弹出缺少 DLL 的错误）
#ifndef QT_DEBUG
    if ((*mConfig)["开机自启动"] == "true")
    {
        if (!UAC::setApplicationStartup(true))
        {
            saveConfigToDB("开机自启动", "false");
            (*mConfig)["开机自启动"] = "false";
        }
    }
#endif

    // 加载tool的配置：启用状态、热键等等
    ToolManager& toolManager = ToolManager::instance();
    const ToolInfoMap& allToolsInfo = toolManager.getAllTools();
    for (const QString &toolId : toolManager.toolIds())
    {
        const ToolInfo &toolInfo = allToolsInfo.value(toolId);

        // 启用状态
        bool enabled = loadConfigFromDB("enable:" + toolInfo.Name, "true") == "true" ? true : false;
        mConfig->insert("enable:" + toolInfo.Name, enabled ? "true" : "false");
        if (enabled)
            toolManager.createTool(toolId);
        else
            toolManager.disableTool(toolId);

        // 热键
        for (const auto& hotkey : toolInfo.HotkeyList)
        {
            QString name = QString("hotkey:%1:%2").arg(toolInfo.Name).arg(hotkey.Name);
            QString hotkeyValue = loadConfigFromDB(name, "");
            HotkeyInfo hotkeyInfo{"", false, 0};
            mConfig->insert(name, hotkeyValue);
            mHotkeyMap->insert(name, hotkeyInfo);
            if (enabled && !hotkeyValue.isEmpty())
                registerHotkey(name, QKeySequence(hotkeyValue));
        }
    }
}

Settings::~Settings()
{
    delete mHotkeyManager;
    delete mHotkeyIdMap;
    delete mHotkeyMap;
    delete mConfig;
    delete mNetworkManager;
    mdb.close();
}

QString Settings::loadConfig(const QString &key) const
{
    return mConfig->value(key, QString());
}

bool Settings::saveConfig(const QString &key, const QString &value)
{
    if (saveConfigToDB(key, value))
    {
        mConfig->insert(key, value);

        // 日志相关设置立即应用到日志处理器
        if (key == "日志等级")
            LogHandler::instance().setLogLevel(LogHandler::logLevelFromString(value));
        else if (key == "日志轮转方式")
            LogHandler::instance().setRotateMode(value == "大小" ? SizeRotate : DateRotate);
        else if (key == "日志轮转大小")
            LogHandler::instance().setMaxSizeMB(value.toInt());
        else if (key == "日志轮转数量")
            LogHandler::instance().setMaxBackupCount(value.toInt());
        else if (key.startsWith(QLatin1String("enable:")))
            // 工具启用状态切换时同步该工具的全局热键
            updateToolHotkeys(key.mid(7), value == "true");

        return true;
    }
    return false;
}

void Settings::updateToolHotkeys(const QString &toolName, bool enabled)
{
    const QString prefix = QStringLiteral("hotkey:%1:").arg(toolName);
    for (auto it = mConfig->constBegin(); it != mConfig->constEnd(); ++it)
    {
        if (!it.key().startsWith(prefix))
            continue;
        const QString hotkeyKey = it.key();
        if (enabled) {
            if (it.value().isEmpty())
                continue;
            // 禁用期间已注销，重新启用时按保存的配置恢复注册
            if (!mHotkeyMap->contains(hotkeyKey) || mHotkeyMap->value(hotkeyKey).id == 0)
                registerHotkey(hotkeyKey, QKeySequence(it.value()));
        } else {
            if (mHotkeyMap->contains(hotkeyKey))
                unregisterHotkey(hotkeyKey);
        }
    }
}

bool Settings::registerHotkey(const QString &key, const QKeySequence &keySequence)
{
    // 工具未启用时不占用系统热键，配置值仍由 saveConfig 保存，启用后恢复注册
    const QString toolName = hotkeyToolName(key);
    if (!toolName.isEmpty() && !ToolManager::instance().toolEnabled(toolName)) {
        (*mHotkeyMap)[key].id = 0;
        (*mHotkeyMap)[key].sign = false;
        (*mHotkeyMap)[key].key = "";
        return true;
    }

    for (int id=1; id <= mHotkeyMap->size()+1; id++)
    {   // 找一个未使用的id
        if (mHotkeyIdMap->contains(id))
            continue;

        qInfo() << "注册快捷键:" << key.mid(7) << keySequence.toString();
        qDebug() << "操作id:" << keySequence.toString() << id;
        bool res = mHotkeyManager->registerHotkey(id, keySequence);
        mHotkeyIdMap->insert(id, key);
        (*mHotkeyMap)[key].id = id;
        (*mHotkeyMap)[key].sign = res;
        (*mHotkeyMap)[key].key = QString(keySequence.toString());
        return res;
    }
    return false;
}

void Settings::unregisterHotkey(const QString &key)
{
    if (!mHotkeyMap->contains(key))
        return;

    int id = mHotkeyMap->value(key).id;
    if (id > 0) {
        mHotkeyManager->unregisterHotkey(id);
        mHotkeyIdMap->remove(id);
    }
    (*mHotkeyMap)[key].id = 0;
    (*mHotkeyMap)[key].sign = false;
    (*mHotkeyMap)[key].key = "";
}

bool Settings::queryHotkeyState(const QString &key)
{
    if (!mHotkeyMap->contains(key))
        return false;
    return mHotkeyMap->value(key).sign;
}

bool Settings::isHotkeyConflict(const QString &key)
{
    if (!mHotkeyMap->contains(key))
        return false;
    const QString toolName = hotkeyToolName(key);
    if (!toolName.isEmpty() && !ToolManager::instance().toolEnabled(toolName))
        return false;
    const HotkeyInfo &info = mHotkeyMap->value(key);
    // 已设置热键值，但注册失败（sign == false）→ 冲突
    return !info.key.isEmpty() && !info.sign;
}

bool Settings::setApplicationStartup(bool enabled)
{
    return UAC::setApplicationStartup(enabled);
}

QString Settings::logDirPath() const
{
    return QDir(DIR_LOG).absolutePath();
}

QString Settings::readTextFile(const QString &filePath) const
{
    // qrc:/ 前缀转换为 :/（QFile 不识别 qrc: scheme）
    QString path = filePath;
    if (path.startsWith("qrc:/"))
        path = ":" + path.mid(4);

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString();
    const QString content = QString::fromUtf8(file.readAll());
    file.close();
    return content;
}

// 根据配置应用/刷新定时检测更新
void Settings::applyUpdateTimer()
{
    bool autoUpdate = mConfig->value("自动更新", "true") == "true";
    int interval = mConfig->value("检测间隔", "0").toInt();

    if (autoUpdate && interval > 0) {
        // 检测间隔单位为小时，转换为毫秒
        mUpdateTimer->start(interval * 60 * 60 * 1000);
        qInfo() << QString("定时检测更新已启用，间隔 %1 小时").arg(interval);
    } else {
        mUpdateTimer->stop();
    }
}

// 自动检测更新（启动/定时触发）
void Settings::autoCheckForUpdates()
{
    sendCheckRequest(true);
}


// 初始化数据库配置
bool Settings::initializeDatabase()
{
    if (!mdbDir.exists()) mdbDir.mkpath(".");

    if (QSqlDatabase::contains(mdbName))
        mdb = QSqlDatabase::database(mdbName);
    else
    {
        mdb = QSqlDatabase::addDatabase("QSQLITE", mdbName);
        mdb.setDatabaseName(mdbDir.filePath(mdbName));
    }

    if (!mdb.open())
    {
        qCritical() << "Failed to open the database:" << mdb.lastError().text();
        return false;
    }

    QSqlQuery query(mdb);
    return query.exec("CREATE TABLE IF NOT EXISTS settings ("
                      "key TEXT PRIMARY KEY,"
                      "value TEXT)");
}


// 保存配置
bool Settings::saveConfigToDB(const QString &key, const QString &value) const
{
    if (!mdb.isOpen()) {
        qWarning() << "Database is not open, save data failed";
        return false;
    }

    qDebug() << "Insert Data, Key:" << key << ", value:"
             << (key == QStringLiteral("优选更新源") ? sourceDisplayName(value) : value);

    QSqlQuery query(mdb);
    query.prepare("INSERT OR REPLACE INTO settings (key, value) VALUES (:key, :value)");
    query.bindValue(":key", key);
    query.bindValue(":value", value);

    if (!query.exec()) {
        qCritical() << "Failed to save setting:" << query.lastError().text();
        return false;
    }

    return true;
}

// 加载配置
QString Settings::loadConfigFromDB(const QString &key, const QString &defaultValue) const
{
    if (!mdb.isOpen()) {
        qWarning() << "Database is not open, load data failed";
        return defaultValue;
    }

    QSqlQuery query(mdb);
    query.prepare("SELECT value FROM settings WHERE key = :key");
    query.bindValue(":key", key);

    if (!query.exec()) {
        qCritical() << "Load setting failed:" << query.lastError().text();
        return defaultValue;
    }

    if (!query.next()) {
        qDebug() << "Load setting failed: select result is null of " + key;
        if (!defaultValue.isNull())
            saveConfigToDB(key, defaultValue);
        return defaultValue;
    }

    return query.value(0).toString();
}

void Settings::showWindow()
{
    // QML 主窗口承载首选项界面；此处仅请求展示
    emit showWindowRequested();

    // 首次打开首选项时，按需弹出更新内容弹窗
    showUpdateDialogIfNeeded();
}

// 预热窗口：QML 引擎启动时已自动完成资源加载，无需离屏预热
void Settings::prewarmWindow()
{
    // 无操作，保留接口兼容
}

void Settings::onHotkeyPressed(int id)
{
    QStringList infos = mHotkeyIdMap->value(id).split(":");
    if (infos.size() < 3)
        return;
    qDebug() << QString("id: %1, tool: %2, enevt: %3").arg(id).arg(infos[1]).arg(infos[2]).toUtf8().constData();
    ToolModel *tool = ToolManager::instance().getCreatedTool(infos[1]);
    if (tool != nullptr && ToolManager::instance().toolEnabled(infos[1]))
        tool->hotKeyEvent(infos[2]);
}

void Settings::onToolActiveChanged()
{
    emit toolActiveChanged();
}

// 主动检测更新（手动点击）
void Settings::checkForUpdates()
{
    // 已有更新正在下载或已就绪，忽略手动检查，避免重置状态重复下载
    if (mUpdateState == UpdateDownloading || mUpdateState == UpdateReady) {
        qInfo() << "已有更新进行中，忽略手动检查";
        return;
    }
    sendCheckRequest(false);
}

// 发起更新检查：并发探测静态更新清单（官方地址 + 国内加速源），全部失败后回退 GitHub API
void Settings::sendCheckRequest(bool isAuto)
{
    qInfo() << (isAuto ? "自动" : "手动") << "检查更新...";
    mCheckIsAuto = isAuto;
    sendManifestRequest(isAuto);
}

void Settings::cancelManifestRequests()
{
    const QList<QNetworkReply*> pending = mManifestReplies;
    mManifestReplies.clear();
    for (QNetworkReply *reply : pending) {
        if (!reply)
            continue;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void Settings::sendManifestRequest(bool isAuto)
{
    cancelManifestRequests();
    mManifestResolved = false;
    mManifestHasFallback = false;
    mManifestFallbackVersion.clear();
    mManifestFallbackChangelog.clear();
    mManifestFallbackMirrors.clear();
    mManifestFallbackSha256.clear();
    mManifestFallbackSize = 0;

    const QStringList urls = updateManifestCandidateUrls();
    if (urls.isEmpty()) {
        sendGitHubApiRequest(isAuto);
        return;
    }

    qInfo() << "探测更新清单，候选源:" << urls.size() << "个";
    for (const QString &url : urls) {
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setHeader(QNetworkRequest::UserAgentHeader, "LazyDogTools");
        request.setRawHeader("Accept", "application/json");
        request.setTransferTimeout(6000);

        QNetworkReply *reply = mNetworkManager->get(request);
        reply->setProperty("sourceUrl", url);
        mManifestReplies.append(reply);
        connect(reply, &QNetworkReply::finished, this, &Settings::onManifestReplyed);
    }
}

void Settings::onManifestReplyed()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;
    const QString replyUrl = sourceDisplayName(reply->property("sourceUrl").toString());
    const bool ok = (reply->error() == QNetworkReply::NoError);
    const QString replyError = reply->errorString();
    const QByteArray data = ok ? reply->readAll() : QByteArray();
    reply->deleteLater();

    if (!mManifestReplies.removeOne(reply))
        return;  // 已被提前取消/忽略

    if (mManifestResolved)
        return;

    bool parsed = false;
    QString version;
    QStringList mirrors;
    QString changelog;
    qint64 expectedSize = 0;
    QString sha256;

    if (ok) {
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
        if (parseError.error == QJsonParseError::NoError && doc.isObject()) {
            const QJsonObject obj = doc.object();
            version = obj.value("version").toString().trimmed();
            if (version.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
                version.remove(0, 1);

            const QJsonArray mirrorArray = obj.value("mirrors").toArray();
            for (int i = 0; i < mirrorArray.size(); ++i) {
                const QString mirror = mirrorArray.at(i).toString().trimmed();
                // 清单镜像仅接受 HTTPS，防止下载链路被降级篡改
                if (mirror.startsWith(QLatin1String("https://"), Qt::CaseInsensitive))
                    mirrors.append(mirror);
            }

            changelog = obj.value("changelog").toString();
            expectedSize = obj.value("size").toVariant().toLongLong();
            sha256 = obj.value("sha256").toString().trimmed().toLower();
            parsed = (!version.isEmpty() && !mirrors.isEmpty());
        }
    }

    if (parsed) {
        qInfo() << "更新清单响应: 源" << replyUrl << "版本:" << version
                << "镜像数:" << mirrors.size();
        // 任一源给出高于当前版本的清单就立即采用，避免等待慢源
        if (checkVersion(version)) {
            mManifestResolved = true;
            cancelManifestRequests();
            processUpdateInfo(mCheckIsAuto, version, mirrors, changelog,
                              expectedSize, sha256);
            return;
        }
        // 暂无更新版本的清单先保留，继续等待其他源，避免被缓存旧清单提前判定
        if (!mManifestHasFallback) {
            mManifestHasFallback = true;
            mManifestFallbackVersion = version;
            mManifestFallbackChangelog = changelog;
            mManifestFallbackMirrors = mirrors;
            mManifestFallbackSize = expectedSize;
            mManifestFallbackSha256 = sha256;
        }
    } else {
        qWarning() << "更新清单源不可用: 源" << replyUrl
                   << (ok ? QStringLiteral("内容格式无效") : replyError);
    }

    if (!mManifestReplies.isEmpty())
        return;

    // 所有源均响应完成
    mManifestResolved = true;
    if (mManifestHasFallback) {
        processUpdateInfo(mCheckIsAuto, mManifestFallbackVersion,
                          mManifestFallbackMirrors, mManifestFallbackChangelog,
                          mManifestFallbackSize, mManifestFallbackSha256);
    } else {
        // 清单源全部失败：回退旧的 GitHub API 检查
        sendGitHubApiRequest(mCheckIsAuto);
    }
}

void Settings::sendGitHubApiRequest(bool isAuto)
{
    qInfo() << "改用 GitHub API 检查更新...";
    QNetworkRequest request(QString(GITHUB_API_URL));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "LazyDogTools");
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(8000);

    QNetworkReply *reply = mNetworkManager->get(request);
    reply->setProperty("isAuto", isAuto);
    connect(reply, SIGNAL(finished()), this, SLOT(onUpdateReplyed()));
}

void Settings::onUpdateReplyed()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;

    const bool isAuto = reply->property("isAuto").toBool();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "更新检查失败:" << reply->errorString();
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "检查更新失败, 请检查网络然后稍后重试。");
        return;
    }

    const QByteArray data = reply->readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull()) {
        qWarning() << "更新检查失败: 无效的更新信息格式";
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "检查更新失败: 无有效的更新信息");
        return;
    }

    const QJsonObject obj = doc.object();
    QString latestVersion = obj["tag_name"].toString();
    if (latestVersion.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        latestVersion.remove(0, 1);
    QString updateFileUrl;
    const QJsonValue assetsValue = obj.value("assets");
    if (assetsValue.isArray()) {
        const QJsonArray assets = assetsValue.toArray();
        for (int i = 0; i < assets.size(); ++i) {
            const QJsonObject asset = assets.at(i).toObject();
            const QString name = asset.value("name").toString();
            if (name.endsWith(".zip")) {
                updateFileUrl = asset.value("browser_download_url").toString();
                // 从文件名提取版本：LazyDogTools_v0.0.5.Beta.zip -> 0.0.5.Beta
                int vIndex = name.indexOf("_v");
                if (vIndex >= 0) {
                    QString fileVersion = name.mid(vIndex + 2);
                    fileVersion.remove(".zip");
                    latestVersion = fileVersion;
                }
                break;
            }
        }
    }
    const QString changelog = obj.value("body").toString();

    if (latestVersion.isEmpty() || updateFileUrl.isEmpty()) {
        qWarning() << "更新检查失败: 未找到有效的版本或更新包信息";
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "更新检查失败: 未找到有效的更新包。");
        return;
    }

    processUpdateInfo(isAuto, latestVersion, QStringList{updateFileUrl},
                      changelog, 0, QString());
}

void Settings::processUpdateInfo(bool isAuto, const QString &version, const QStringList &mirrors,
                                 const QString &changelog, qint64 expectedSize,
                                 const QString &sha256)
{
    qDebug() << "更新信息:" << "版本:" << version << "镜像数:" << mirrors.size()
             << "大小:" << expectedSize
             << "SHA256:" << (sha256.isEmpty() ? QStringLiteral("无") : sha256);

    if (version.isEmpty() || mirrors.isEmpty()) {
        qWarning() << "更新检查失败: 未找到有效的版本或更新包信息";
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "更新检查失败: 未找到有效的更新包。");
        return;
    }

    if (!checkVersion(version)) {
        qInfo() << "当前已是最新版本。";
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "当前已是最新版本。");
        return;
    }

    qInfo() << "发现新版本:" << version;

    // 已有更新正在下载或已就绪，忽略本次检查结果，避免重置状态重复下载
    if (mUpdateState == UpdateDownloading || mUpdateState == UpdateReady) {
        qInfo() << "已有更新进行中，忽略本次检查结果";
        return;
    }

    // 版本变化时清理旧版本残留的安装包；断点文件仅在同一版本且校验信息一致时保留
    if (mUpdateVersion != version)
        QFile::remove(QDir(appDirPath()).absoluteFilePath("update.zip"));
    if (!downloadPartMatches(version, expectedSize, sha256)) {
        removeDownloadPartFiles();
    } else {
        const QFileInfo partInfo(downloadPartPath());
        if (!partInfo.exists() || partInfo.size() <= 0
                || (expectedSize > 0 && partInfo.size() >= expectedSize)) {
            removeDownloadPartFiles();
        }
    }

    mUpdateVersion = version;
    // 把 GitHub 链接展开为各加速源 + 官方地址；MinIO 等非 GitHub 源保持原顺序
    mUpdateMirrors = expandMirrorUrls(mirrors);
    mUpdateChangelog = changelog;
    mUpdateExpectedSize = expectedSize > 0 ? expectedSize : 0;
    mUpdateSha256 = sha256;

    // 记忆上次成功的下载源，下次优先尝试
    const QString preferred = loadConfigFromDB("优选更新源", "");
    if (!preferred.isEmpty()) {
        const int idx = mUpdateMirrors.indexOf(preferred);
        if (idx > 0)
            mUpdateMirrors.move(idx, 0);
    }

    mUpdateState = UpdateAvailable;
    emit updateStateChanged();

    if (isAuto) {
        // 自动检测：开启自动下载则静默下载，否则托盘通知
        if (mConfig->value("自动下载", "false") == "true") {
            downloadUpPack(true);
        } else {
            mPendingUpdateDialog = true;
            TrayManager::instance().showMessage("发现新版本",
                QString("发现新版本 v%1，请到“首选项”中更新").arg(version));
        }
    } else {
        // 主动检测：立即弹更新内容弹窗，由 QML 侧按钮触发下载
        showUpdateDialog("发现新版本", "立即下载", true);
    }
}

void Settings::downloadLatestUpdate()
{
    downloadUpPack(false);
}

QString Settings::downloadPartPath()
{
    return QDir(appDirPath()).absoluteFilePath("update.zip.part");
}

QString Settings::downloadPartMetaPath()
{
    return downloadPartPath() + QStringLiteral(".json");
}

void Settings::saveDownloadMeta() const
{
    if (mUpdateSha256.isEmpty())
        return;
    QJsonObject obj;
    obj.insert("version", mUpdateVersion);
    obj.insert("size", mUpdateExpectedSize);
    obj.insert("sha256", mUpdateSha256);
    obj.insert("updatedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    QFile file(downloadPartMetaPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "无法写入断点续传信息:" << file.fileName();
        return;
    }
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    file.close();
}

bool Settings::downloadPartMatches(const QString &version, qint64 expectedSize,
                                   const QString &sha256) const
{
    // 没有 SHA-256 的兜底路径不跨会话续传，避免同名文件内容变化导致拼接损坏
    if (sha256.isEmpty())
        return false;
    QFile file(downloadPartMetaPath());
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject())
        return false;
    const QJsonObject obj = doc.object();
    if (obj.value("version").toString() != version)
        return false;
    if (obj.value("sha256").toString().compare(sha256, Qt::CaseInsensitive) != 0)
        return false;
    if (expectedSize > 0 && obj.value("size").toVariant().toLongLong() != expectedSize)
        return false;
    return true;
}

void Settings::removeDownloadPartFiles()
{
    QFile::remove(downloadPartPath());
    QFile::remove(downloadPartMetaPath());
}

void Settings::downloadUpPack(bool silent)
{
    if (mUpdateMirrors.isEmpty()) {
        qWarning() << "下载链接为空，无法下载更新包";
        mUpdateState = UpdateAvailable;
        emit updateStateChanged();
        TrayManager::instance().showMessage("检查更新", "未找到可用的更新包下载链接。");
        return;
    }

    mDownloadSilent = silent;
    mDownloadMirrorIndex = 0;
    mDownloadRound = 0;
    mUpdateState = UpdateDownloading;
    mDownloadedBytes = 0;
    mUpdateTotalSize = mUpdateExpectedSize;
    mUpdateProgress = 0.0;
    mUpdateSourceName.clear();
    emit updateStateChanged();
    emit updateProgressChanged();

    if (!silent)
        TrayManager::instance().showMessage("检查更新", "开始下载更新包,在更新就绪后会通知您。");

    startDownloadAttempt();
}

void Settings::startDownloadAttempt()
{
    if (mDownloadReply) {
        mDownloadReply->disconnect(this);
        mDownloadReply->deleteLater();
        mDownloadReply = nullptr;
    }
    if (mDownloadFile.isOpen())
        mDownloadFile.close();
    if (mUpdateMirrors.isEmpty())
        return;
    if (mDownloadMirrorIndex < 0 || mDownloadMirrorIndex >= mUpdateMirrors.size())
        mDownloadMirrorIndex = 0;

    const QString url = mUpdateMirrors.at(mDownloadMirrorIndex);
    const QString partPath = downloadPartPath();

    // 持久化断点信息，支持应用重启后继续续传（校验信息不一致时由 processUpdateInfo 清理）
    saveDownloadMeta();

    qint64 resumeOffset = 0;
    const QFileInfo partInfo(partPath);
    if (partInfo.exists() && partInfo.size() > 0) {
        if (mUpdateExpectedSize > 0 && partInfo.size() >= mUpdateExpectedSize)
            QFile::remove(partPath);
        else
            resumeOffset = partInfo.size();
    }

    mDownloadResumeOffset = resumeOffset;
    mDownloadedBytes = resumeOffset;
    if (mUpdateTotalSize <= 0 && mUpdateExpectedSize > 0)
        mUpdateTotalSize = mUpdateExpectedSize;
    mUpdateProgress = (mUpdateTotalSize > 0)
            ? qBound(0.0, double(mDownloadedBytes) / double(mUpdateTotalSize), 1.0)
            : 0.0;
    mUpdateSourceName = sourceDisplayName(url);
    mProgressTimer.restart();
    emit updateProgressChanged();

    qInfo() << "开始下载更新包: 源" << mUpdateSourceName
            << "续传偏移:" << resumeOffset
            << "轮次:" << (mDownloadRound + 1)
            << "源序号:" << (mDownloadMirrorIndex + 1) << "/" << mUpdateMirrors.size();

    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, "LazyDogTools");
    // 无数据超时：连接或传输中途长时间无数据时中止并自动切换源
    request.setTransferTimeout(15000);
    if (resumeOffset > 0) {
        request.setRawHeader("Range",
            QByteArray("bytes=") + QByteArray::number(resumeOffset) + "-");
    }

    QNetworkReply *reply = mNetworkManager->get(request);
    mDownloadReply = reply;
    connect(reply, &QNetworkReply::metaDataChanged, this, &Settings::onDownloadMetaDataChanged);
    connect(reply, &QNetworkReply::readyRead, this, &Settings::onDownloadReadyRead);
    connect(reply, &QNetworkReply::finished, this, &Settings::onDownloadFinished);
}

bool Settings::ensureDownloadFileOpen(QNetworkReply *reply)
{
    if (!reply)
        return false;
    if (mDownloadFile.isOpen())
        return true;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    bool append = false;
    if (mDownloadResumeOffset > 0) {
        if (status == 206) {
            append = true;
        } else {
            // 服务端未按 Range 返回 206（通常返回 200）：不支持断点续传，从头写入
            mDownloadResumeOffset = 0;
            mDownloadedBytes = 0;
            mUpdateProgress = 0.0;
        }
    }

    const QIODevice::OpenMode mode = append
            ? (QIODevice::WriteOnly | QIODevice::Append)
            : (QIODevice::WriteOnly | QIODevice::Truncate);
    mDownloadFile.setFileName(downloadPartPath());
    if (!mDownloadFile.open(mode)) {
        qWarning() << "无法写入更新包文件:" << mDownloadFile.fileName()
                   << mDownloadFile.errorString();
        return false;
    }
    return true;
}

void Settings::onDownloadMetaDataChanged()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply || reply != mDownloadReply)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 416) {
        // Range 超出范围：清理残缺文件，由 finished 统一重试当前镜像
        return;
    }
    if (status < 200 || status >= 300)
        return;

    // 校验服务端返回的分段起始位置，避免错误拼接导致文件损坏
    if (status == 206 && mDownloadResumeOffset > 0) {
        qint64 rangeStart = -1;
        if (contentRangeStart(reply, rangeStart) && rangeStart != mDownloadResumeOffset) {
            qWarning() << "断点续传范围不匹配，期望:" << mDownloadResumeOffset
                       << "实际:" << rangeStart;
            reply->setProperty("rangeMismatch", true);
            reply->abort();
            return;
        }
    }

    ensureDownloadFileOpen(reply);

    // 清单未提供 size（旧的 GitHub API 兜底路径）：用响应头估算总大小
    if (mUpdateExpectedSize <= 0) {
        const QVariant lengthVar = reply->header(QNetworkRequest::ContentLengthHeader);
        bool ok = false;
        const qint64 length = lengthVar.toLongLong(&ok);
        if (ok && length > 0)
            mUpdateTotalSize = (status == 206 ? mDownloadResumeOffset : 0) + length;
        if (mUpdateTotalSize > 0)
            mUpdateProgress = qBound(0.0, double(mDownloadedBytes) / double(mUpdateTotalSize), 1.0);
        emit updateProgressChanged();
    }
}

void Settings::onDownloadReadyRead()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply || reply != mDownloadReply)
        return;

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400) {
        reply->readAll();  // 丢弃错误响应体，由 finished 统一处理
        return;
    }
    if (!ensureDownloadFileOpen(reply)) {
        reply->setProperty("failReason", QStringLiteral("无法写入更新包文件"));
        reply->abort();
        return;
    }

    const QByteArray chunk = reply->readAll();
    if (chunk.isEmpty())
        return;
    if (mDownloadFile.write(chunk) != chunk.size()) {
        qWarning() << "写入更新包失败:" << mDownloadFile.errorString();
        mDownloadFile.close();
        QFile::remove(downloadPartPath());
        mDownloadResumeOffset = 0;
        mDownloadedBytes = 0;
        mUpdateProgress = 0.0;
        reply->setProperty("failReason", QStringLiteral("无法写入更新包文件"));
        reply->abort();
        return;
    }

    mDownloadedBytes += chunk.size();
    if (mUpdateTotalSize > 0) {
        mUpdateProgress = qBound(0.0, double(mDownloadedBytes) / double(mUpdateTotalSize), 1.0);
    }
    if (mProgressTimer.elapsed() >= 80) {
        mProgressTimer.restart();
        emit updateProgressChanged();
    }
}

bool Settings::verifyDownloadedFile(QString &error)
{
    const QString partPath = downloadPartPath();
    const QFileInfo info(partPath);
    if (!info.exists() || info.size() <= 0) {
        error = QStringLiteral("下载的更新包为空");
        return false;
    }
    if (mUpdateExpectedSize > 0 && info.size() != mUpdateExpectedSize) {
        error = QStringLiteral("更新包大小不匹配 (%1/%2)")
                .arg(info.size()).arg(mUpdateExpectedSize);
        return false;
    }
    if (!mUpdateSha256.isEmpty()) {
        QFile file(partPath);
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("无法读取下载的更新包");
            return false;
        }
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!hash.addData(&file)) {
            error = QStringLiteral("无法计算更新包校验值");
            return false;
        }
        const QString actual = QString::fromLatin1(hash.result().toHex());
        if (actual.compare(mUpdateSha256, Qt::CaseInsensitive) != 0) {
            qWarning() << "更新包 SHA-256 不匹配: 期望" << mUpdateSha256
                       << "实际" << actual;
            error = QStringLiteral("更新包校验失败 (SHA-256 不匹配)");
            return false;
        }
        qInfo() << "更新包校验通过: 大小" << info.size()
                << "SHA-256" << actual;
    } else {
        qWarning() << "更新清单未提供 SHA-256，仅校验文件大小";
    }
    return true;
}

void Settings::failoverDownload(const QString &error)
{
    if (mUpdateState != UpdateDownloading)
        return;

    qWarning() << "下载更新包失败:" << error;
    if (mDownloadReply) {
        mDownloadReply->disconnect(this);
        mDownloadReply->deleteLater();
        mDownloadReply = nullptr;
    }
    if (mDownloadFile.isOpen())
        mDownloadFile.close();

    ++mDownloadMirrorIndex;
    if (mDownloadMirrorIndex >= mUpdateMirrors.size()) {
        ++mDownloadRound;
        mDownloadMirrorIndex = 0;
    }

    const int maxRounds = 2;
    if (mDownloadRound >= maxRounds || mUpdateMirrors.isEmpty()) {
        mUpdateState = UpdateAvailable;
        emit updateStateChanged();
        emit updateProgressChanged();
        TrayManager::instance().showMessage("检查更新",
            QString("下载更新包失败: %1").arg(error));
        return;
    }

    qInfo() << "切换下载源重试:" << (mDownloadMirrorIndex + 1) << "/" << mUpdateMirrors.size()
            << "轮次:" << (mDownloadRound + 1);
    QTimer::singleShot(150, this, [this]() {
        if (mUpdateState == UpdateDownloading)
            startDownloadAttempt();
    });
}

void Settings::onDownloadFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply || reply != mDownloadReply)
        return;
    mDownloadReply = nullptr;

    const bool silent = mDownloadSilent;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netError = reply->error();
    const QString errorString = reply->errorString();
    const QString failReason = reply->property("failReason").toString();
    const bool rangeMismatch = reply->property("rangeMismatch").toBool();

    if (status == 416 || rangeMismatch) {
        reply->deleteLater();
        if (mDownloadFile.isOpen())
            mDownloadFile.close();
        QFile::remove(downloadPartPath());
        mDownloadResumeOffset = 0;
        mDownloadedBytes = 0;
        mUpdateProgress = 0.0;
        QTimer::singleShot(100, this, [this]() {
            if (mUpdateState == UpdateDownloading)
                startDownloadAttempt();
        });
        return;
    }

    if (netError == QNetworkReply::NoError && status >= 200 && status < 300) {
        if (!ensureDownloadFileOpen(reply)) {
            const QString reason = QStringLiteral("无法写入更新包文件");
            reply->deleteLater();
            if (mDownloadFile.isOpen())
                mDownloadFile.close();
            failoverDownload(reason);
            return;
        }
        const QByteArray tail = reply->readAll();
        if (!tail.isEmpty()) {
            if (mDownloadFile.write(tail) != tail.size()) {
                reply->deleteLater();
                mDownloadFile.close();
                QFile::remove(downloadPartPath());
                mDownloadResumeOffset = 0;
                mDownloadedBytes = 0;
                mUpdateProgress = 0.0;
                failoverDownload(QStringLiteral("无法写入更新包文件"));
                return;
            }
            mDownloadedBytes += tail.size();
            if (mUpdateTotalSize > 0)
                mUpdateProgress = qBound(0.0, double(mDownloadedBytes) / double(mUpdateTotalSize), 1.0);
        }
    }

    if (mDownloadFile.isOpen())
        mDownloadFile.close();
    reply->deleteLater();

    if (netError != QNetworkReply::NoError) {
        failoverDownload(!failReason.isEmpty() ? failReason : errorString);
        return;
    }

    if (netError == QNetworkReply::NoError && status != 0
            && (status < 200 || status >= 300)) {
        failoverDownload(QStringLiteral("服务器响应异常 (HTTP %1)").arg(status));
        return;
    }

    QString verifyError;
    if (!verifyDownloadedFile(verifyError)) {
        qWarning() << "更新包校验失败:" << verifyError;
        removeDownloadPartFiles();
        mDownloadResumeOffset = 0;
        mDownloadedBytes = 0;
        mUpdateProgress = 0.0;
        failoverDownload(verifyError);
        return;
    }

    const QString partPath = downloadPartPath();
    const QString filePath = QDir(appDirPath()).absoluteFilePath("update.zip");
    QFile::remove(filePath);
    if (!QFile::rename(partPath, filePath)) {
        qWarning() << "无法保存更新包文件:" << filePath;
        failoverDownload(QStringLiteral("无法保存更新包文件"));
        return;
    }
    QFile::remove(downloadPartMetaPath());

    if (mUpdateTotalSize <= 0)
        mUpdateTotalSize = mDownloadedBytes;
    mUpdateProgress = 1.0;
    emit updateProgressChanged();

    // 记忆本次成功的下载源，后续优先尝试
    if (mDownloadMirrorIndex >= 0 && mDownloadMirrorIndex < mUpdateMirrors.size())
        saveConfigToDB("优选更新源", mUpdateMirrors.at(mDownloadMirrorIndex));

    qInfo() << "更新包下载完成:" << filePath << "大小:" << mDownloadedBytes;

    // 解压更新包到 update/ 目录
    if (!prepareUpdate(filePath)) {
        mUpdateState = UpdateAvailable;
        emit updateStateChanged();
        TrayManager::instance().showMessage("检查更新", "解压更新包失败");
        return;
    }

    // 持久化版本号和更新日志，供重启后读取
    const QString updateDir = updateDirPath();
    QFile versionFile(QDir(updateDir).absoluteFilePath("version.txt"));
    if (versionFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        versionFile.write(mUpdateVersion.toUtf8());
        versionFile.close();
    } else {
        qWarning() << "写入更新版本信息失败:" << versionFile.fileName();
    }
    QFile changelogFile(QDir(updateDir).absoluteFilePath("changelog.md"));
    if (changelogFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        changelogFile.write(mUpdateChangelog.toUtf8());
        changelogFile.close();
    } else {
        qWarning() << "写入更新日志失败:" << changelogFile.fileName();
    }

    // 更新就绪
    mUpdateState = UpdateReady;
    emit updateStateChanged();

    if (silent) {
        // 自动下载完成：标记待弹窗（打开首选项时提示安装）
        mPendingUpdateDialog = true;
        TrayManager::instance().showMessage("更新就绪",
            QString("新版本 v%1 已下载完成，请到“首选项”中安装").arg(mUpdateVersion));
    } else {
        TrayManager::instance().showMessage("更新就绪",
            QString("新版本 v%1 已下载完成").arg(mUpdateVersion));
        // 仅当程序处于前台时主动弹窗，否则只通过系统托盘提示
        const QWindow *focus = QGuiApplication::focusWindow();
        if (focus && focus->isVisible() && focus->isActive())
            showUpdateDialog("更新就绪", "立即安装", true);
    }
}

bool Settings::checkVersion(const QString &remoteVersion)
{
    qDebug() << "当前版本:" << CURRENT_VERSION << "远程版本:" << remoteVersion;
    QStringList currentParts = QString(CURRENT_VERSION).split('.');
    QStringList remoteParts = remoteVersion.split('.');

    // 确保至少有3个部分
    while (currentParts.size() < 3) currentParts << "0";
    while (remoteParts.size() < 3) remoteParts << "0";

    for (int i = 0; i < 3; ++i)
    {
        int current = parseVersionPart(currentParts[i]);
        int remote = parseVersionPart(remoteParts[i]);

        if (remote > current) return true;
        if (remote < current) return false;
    }

    return false;
}

// 更新程序，将当前目录下所有文件和文件夹copy到父目录
bool Settings::updateApp()
{
    // 等待旧主进程完全退出，释放待覆盖文件的句柄
    Sleep(1000);
    QDir currentDir(QCoreApplication::applicationDirPath());
    QDir parentDir = currentDir;
    if (!parentDir.cdUp()) {
        qWarning() << "无法访问父目录";
        return false;
    }

    // 确保父目录存在
    if (!parentDir.exists()) {
        qWarning() << "父目录不存在:" << parentDir.absolutePath();
        return false;
    }

    // 获取父目录路径
    QString parentDirPath = parentDir.absolutePath();
    QString currentDirPath = currentDir.absolutePath();

    if (copyDirectory(currentDirPath, parentDirPath))
    {
        qInfo() << "更新成功!";
        QString appPath = QDir::toNativeSeparators(parentDir.absoluteFilePath(APPLICATION_NAME));
        if (!UAC::runArguments("-clear", true, appPath)) {
            qWarning() << "无法启动更新后的程序:" << appPath;
            return false;
        }
        return true;
    }
    else
    {
        qWarning() << "更新失败!";
        return false;
    }
}

bool Settings::copyDirectory(const QString &sourceDirPath, const QString &targetDirPath)
{
    QDir sourceDir(sourceDirPath);
    if (!sourceDir.exists())
        return false;

    QDir targetDir(targetDirPath);
    if (!targetDir.exists() && !QDir().mkpath(targetDirPath))
            return false;

    QFileInfoList fileList = sourceDir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (auto it = fileList.constBegin(); it != fileList.constEnd(); ++it) {
        const QFileInfo &fileInfo = *it;

        // 跳过更新元数据文件（version.txt / changelog.md），避免复制到目标目录
        const QString fileName = fileInfo.fileName();
        if (fileName == "version.txt" || fileName == "changelog.md" || fileName == "update.zip")
            continue;

        // 保护用户数据与日志：更新包不应覆盖本地配置/日志目录
        if (fileInfo.isDir() && (fileName == "data" || fileName == "log" || fileName == "update"))
            continue;

        QString sourcePath = fileInfo.absoluteFilePath();
        QString targetPath = targetDir.filePath(fileInfo.fileName());

        if (fileInfo.isDir()) {
            if (!copyDirectory(sourcePath, targetPath)) {
                qWarning() << "更新目录失败:" << sourcePath;
                return false;
            }
        } else {
            // 如果目标文件存在，先删除它
            if (QFile::exists(targetPath)) {
                QFile targetFile(targetPath);
                if (!targetFile.remove()) {
                    QFile::setPermissions(targetPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                    if (!targetFile.remove()) {
                        qWarning() << "无法删除目标文件:" << targetPath;
                        return false;
                    }
                }
            }

            if (!QFile::copy(sourcePath, targetPath)) {
                qWarning() << "更新文件失败:" << sourcePath;
                return false;
            }
        }
    }
    return true;
}

void Settings::clearUpdate()
{
    QDir tempDirObj(updateDirPath());
    if (tempDirObj.exists()) {
        // 删除前保存更新信息（版本 + 日志），供更新完成后展示更新内容
        QFile versionFile(tempDirObj.absoluteFilePath("version.txt"));
        QFile changelogFile(tempDirObj.absoluteFilePath("changelog.md"));
        QString version, changelog;
        if (versionFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            version = QString::fromUtf8(versionFile.readAll()).trimmed();
            versionFile.close();
        }
        if (changelogFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            changelog = QString::fromUtf8(changelogFile.readAll());
            changelogFile.close();
        }

        // 写入更新完成标记文件，供正常启动后展示（第一行版本号，其余为更新日志）
        if (!version.isEmpty()) {
            const QString dataDir = dataDirPath();
            QDir().mkpath(dataDir);
            QFile markerFile(QDir(dataDir).absoluteFilePath("update_complete.txt"));
            if (markerFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                markerFile.write(version.toUtf8());
                markerFile.write("\n");
                markerFile.write(changelog.toUtf8());
                markerFile.close();
            }
        }

        if (!tempDirObj.removeRecursively())
            qWarning() << "清理更新目录失败，部分文件可能仍被占用:" << tempDirObj.absolutePath();
    }

    // 清理可能残留的更新包与断点文件
    QFile::remove(QDir(appDirPath()).absoluteFilePath("update.zip"));
    removeDownloadPartFiles();

    qInfo() << "更新完成,当前版本:" << CURRENT_VERSION;
}

bool Settings::inflateData(const QByteArray &compressedData, QByteArray &uncompressedData)
{
    if (compressedData.isEmpty()) {
        return false;
    }

    z_stream strm;
    static const int CHUNK_SIZE = 4096;
    char out[CHUNK_SIZE];
    
    // 初始化 zlib
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;
    strm.avail_in = compressedData.size();
    strm.next_in = (Bytef*)compressedData.data();

    int ret = inflateInit2(&strm, -MAX_WBITS);
    if (ret != Z_OK) {
        return false;
    }

    // 解压数据
    do {
        strm.avail_out = CHUNK_SIZE;
        strm.next_out = (Bytef*)out;

        ret = inflate(&strm, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END) {
            inflateEnd(&strm);
            return false;
        }

        uncompressedData.append(out, CHUNK_SIZE - strm.avail_out);
    } while (ret != Z_STREAM_END);

    inflateEnd(&strm);
    return true;
}

bool Settings::extractZip(const QString &zipFile, const QString &targetDir)
{
    QFile file(zipFile);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "无法打开更新包文件:" << zipFile;
        return false;
    }

    const QByteArray data = file.readAll();
    file.close();
    if (data.size() < 22) {
        qWarning() << "更新包文件无效";
        return false;
    }

    auto readU16 = [&data](int offset) -> quint16 {
        if (offset < 0 || offset + 2 > data.size()) return 0;
        return quint16(quint8(data.at(offset)))
             | (quint16(quint8(data.at(offset + 1))) << 8);
    };
    auto readU32 = [&data](int offset) -> quint32 {
        if (offset < 0 || offset + 4 > data.size()) return 0;
        return quint32(quint8(data.at(offset)))
             | (quint32(quint8(data.at(offset + 1))) << 8)
             | (quint32(quint8(data.at(offset + 2))) << 16)
             | (quint32(quint8(data.at(offset + 3))) << 24);
    };

    // 从包尾向前查找中央目录结束记录（EOCD）
    int eocd = -1;
    const int minPos = qMax(0, data.size() - 65557);
    for (int i = data.size() - 22; i >= minPos; --i) {
        if (readU32(i) == 0x06054b50) {
            eocd = i;
            break;
        }
    }
    if (eocd < 0) {
        qWarning() << "更新包缺少 ZIP 中央目录结束记录";
        return false;
    }

    const quint16 entryCount = readU16(eocd + 10);
    const quint32 cdSize = readU32(eocd + 12);
    const quint32 cdOffset = readU32(eocd + 16);
    if (quint64(cdOffset) + quint64(cdSize) > quint64(data.size())) {
        qWarning() << "更新包中央目录范围无效";
        return false;
    }

    const QString rootPath = QDir(targetDir).absolutePath();
    int pos = int(cdOffset);
    for (quint16 index = 0; index < entryCount; ++index) {
        if (readU32(pos) != 0x02014b50) {
            qWarning() << "更新包中央目录项损坏";
            return false;
        }
        const quint16 flags = readU16(pos + 8);
        const quint16 method = readU16(pos + 10);
        const quint32 compSize = readU32(pos + 20);
        const quint16 nameLen = readU16(pos + 28);
        const quint16 extraLen = readU16(pos + 30);
        const quint16 commentLen = readU16(pos + 32);
        const quint32 localOffset = readU32(pos + 42);
        if (pos + 46 + nameLen > data.size()) {
            qWarning() << "更新包文件名范围无效";
            return false;
        }

        const QByteArray nameData = data.mid(pos + 46, nameLen);
        QString fileName = (flags & 0x0800) ? QString::fromUtf8(nameData)
                                            : QString::fromLocal8Bit(nameData);
        fileName.replace(QLatin1Char('\\'), QLatin1Char('/'));
        pos += 46 + nameLen + extraLen + commentLen;

        if (fileName.isEmpty() || fileName.startsWith(QLatin1Char('/'))
                || fileName.contains(QLatin1Char(':'))) {
            qWarning() << "跳过非法更新包路径:" << fileName;
            continue;
        }
        const QStringList parts = fileName.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        bool unsafe = false;
        for (const QString &part : parts) {
            if (part == QLatin1String("..")) {
                unsafe = true;
                break;
            }
        }
        if (unsafe) {
            qWarning() << "跳过非法更新包路径:" << fileName;
            continue;
        }

        const QString destPath = QDir(rootPath).absoluteFilePath(fileName);
        if (fileName.endsWith(QLatin1Char('/'))) {
            QDir().mkpath(destPath);
            continue;
        }
        const QString cleanDest = QDir::cleanPath(destPath);
        if (!cleanDest.startsWith(rootPath + QLatin1Char('/')) && cleanDest != rootPath) {
            qWarning() << "跳过越界更新包路径:" << fileName;
            continue;
        }

        // 从中央目录读取压缩大小（兼容启用数据描述符的 ZIP），
        // 本地文件头仅用于定位压缩数据起始位置
        if (quint64(localOffset) + 30 > quint64(data.size())
                || readU32(int(localOffset)) != 0x04034b50) {
            qWarning() << "更新包本地文件头损坏:" << fileName;
            return false;
        }
        const quint16 localNameLen = readU16(int(localOffset) + 26);
        const quint16 localExtraLen = readU16(int(localOffset) + 28);
        const quint64 dataStart = quint64(localOffset) + 30 + localNameLen + localExtraLen;
        if (dataStart + compSize > quint64(data.size())) {
            qWarning() << "更新包压缩数据范围无效:" << fileName;
            return false;
        }

        const QByteArray compressedData = data.mid(int(dataStart), int(compSize));
        QByteArray uncompressedData;
        if (method == 0) {  // 存储
            uncompressedData = compressedData;
        } else if (method == 8) {  // DEFLATE
            if (!inflateData(compressedData, uncompressedData)) {
                qWarning() << "解压文件失败:" << fileName;
                return false;
            }
        } else {
            qWarning() << "不支持的压缩方法:" << method << fileName;
            return false;
        }

        QDir().mkpath(QFileInfo(destPath).absolutePath());
        QFile outFile(destPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate)
                || outFile.write(uncompressedData) != uncompressedData.size()) {
            qWarning() << "写入更新文件失败:" << destPath;
            return false;
        }
        outFile.close();
    }

    return true;
}

// 解压更新包到 update/ 目录（供安装使用）
bool Settings::prepareUpdate(const QString &zipFilePath)
{
    qInfo() << "准备更新包";
    const QString updateDir = updateDirPath();
    QDir tempDirObj(updateDir);
    if (tempDirObj.exists()) {
        tempDirObj.removeRecursively();
    }
    if (!QDir().mkpath(updateDir)) {
        qWarning() << "无法创建更新目录:" << updateDir;
        QFile::remove(zipFilePath);
        return false;
    }

    if (!extractZip(zipFilePath, updateDir)) {
        qWarning() << "解压更新包失败";
        QDir(updateDir).removeRecursively();
        QFile::remove(zipFilePath);
        return false;
    }
    qInfo() << "解压更新包完成";

    // 兼容压缩包内含顶层目录的发布结构
    flattenUpdateDir(updateDir);
    const QString exePath = QDir(updateDir).absoluteFilePath(APPLICATION_NAME);
    if (!QFile::exists(exePath)) {
        qWarning() << "更新包中未找到主程序:" << exePath;
        QDir(updateDir).removeRecursively();
        QFile::remove(zipFilePath);
        return false;
    }

    QFile::remove(zipFilePath);
    return true;
}

// 安装已就绪的更新（点击"立即安装"或重启后自动提示）
void Settings::installReadyUpdate()
{
    // 请求 QML 侧弹窗确认
    emit updateDialogRequested("更新就绪", mUpdateVersion, mUpdateChangelog,
                               "立即重启", true);
    // 用户在 QML 中确认后调用 doInstallUpdate()；稍后重启则保持 UpdateReady 状态
}

// 实际执行更新安装（不弹确认）
void Settings::doInstallUpdate()
{
    QDir tempDirObj(updateDirPath());
    const QString appPath = QDir::toNativeSeparators(tempDirObj.absoluteFilePath(APPLICATION_NAME));
    if (!QFile::exists(appPath)) {
        qWarning() << "更新程序不存在:" << appPath;
        TrayManager::instance().showMessage("更新失败", "更新文件缺失，请重新下载更新。");
        return;
    }
    if (!UAC::runArguments("-update", true, appPath)) {
        qWarning() << "启动更新程序失败:" << appPath;
        TrayManager::instance().showMessage("更新失败", "无法启动更新程序，请稍后重试。");
        return;
    }
    QCoreApplication::quit();
}

// 检测是否有上次未安装的更新（重启后自动提示安装）
void Settings::checkPendingUpdate()
{
    QDir updateDir(updateDirPath());
    if (!QFile::exists(updateDir.absoluteFilePath(APPLICATION_NAME)))
        return;

    // 读取持久化的版本号
    QFile versionFile(updateDir.absoluteFilePath("version.txt"));
    if (versionFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        mUpdateVersion = QString::fromUtf8(versionFile.readAll()).trimmed();
        versionFile.close();
    }

    // 读取持久化的更新日志
    QFile changelogFile(updateDir.absoluteFilePath("changelog.md"));
    if (changelogFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        mUpdateChangelog = QString::fromUtf8(changelogFile.readAll());
        changelogFile.close();
    }

    qInfo() << "检测到待安装的更新:" << mUpdateVersion;
    mUpdateState = UpdateReady;
    emit updateStateChanged();

    // 下次启动直接执行更新（无需确认），更新完成后展示更新内容
    QTimer::singleShot(1000, this, [this]() {
        doInstallUpdate();
    });
}

// 打开首选项时按需弹出更新内容弹窗
void Settings::showUpdateDialogIfNeeded()
{
    if (!mPendingUpdateDialog) return;
    mPendingUpdateDialog = false;  // 只弹一次

    if (mUpdateState == UpdateAvailable) {
        // 检测到新版本但未下载：提示下载
        showUpdateDialog("发现新版本", "立即下载", true);
    } else if (mUpdateState == UpdateReady) {
        // 新版本已就绪：提示安装（由 QML 侧按钮触发 doInstallUpdate）
        showUpdateDialog("更新就绪", "立即安装", true);
    }
}

// 更新完成后展示更新内容弹窗（"立即体验"）
void Settings::showUpdateCompleteDialogIfNeeded()
{
    QDir dataDir(dataDirPath());
    QFile markerFile(dataDir.absoluteFilePath("update_complete.txt"));
    if (!markerFile.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    const QString content = QString::fromUtf8(markerFile.readAll());
    markerFile.close();

    // 无论是否展示都删除标记文件，避免重复弹出
    QFile::remove(markerFile.fileName());

    // 解析：第一行为版本号，其余为更新日志
    const int newlineIndex = content.indexOf('\n');
    mUpdateVersion = newlineIndex >= 0 ? content.left(newlineIndex).trimmed() : content.trimmed();
    mUpdateChangelog = newlineIndex >= 0 ? content.mid(newlineIndex + 1) : QString();

    if (mUpdateVersion.isEmpty()) return;

    emit updateCompleteRequested(mUpdateVersion, mUpdateChangelog);
}

// 显示更新内容弹窗（信号驱动，QML 侧弹窗；返回 true 表示立即触发主操作）
bool Settings::showUpdateDialog(const QString &title, const QString &actionText, bool allowLater)
{
    emit updateDialogRequested(title, mUpdateVersion, mUpdateChangelog, actionText, allowLater);
    // QML 异步弹窗，按钮动作由 QML 侧调用 downloadLatestUpdate()/doInstallUpdate()
    return false;
}
    
