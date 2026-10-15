/**
 * @file Settings.cpp
 * @author Asteri5m
 * @date 2025-02-07 20:23:46
 * @brief 全局设置
 */

#include "Settings.h"
#include "widgets/SettingsWidget.h"
#include "LogHandler.h"
#include "utils/Custom.h"
#include "TrayManager.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QTimer>
#include <QTextBrowser>
#include <QVBoxLayout>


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

    // 注册开机自启
    if ((*mConfig)["开机自启动"] == "true")
    {
        if (!UAC::setApplicationStartup(true))
        {
            saveConfigToDB("开机自启动", "false");
            (*mConfig)["开机自启动"] = "false";
        }
    }

    // 加载tool的配置：启用状态、热键等等
    ToolManager& toolManager = ToolManager::instance();
    const ToolInfoMap& allToolsInfo = toolManager.getAllTools();
    for (auto it = allToolsInfo.begin(); it != allToolsInfo.end(); ++it)
    {
        // 启用状态
        bool enabled = loadConfigFromDB("enable:" + it->Name, "true") == "true" ? true : false;
        mConfig->insert("enable:" + it->Name, enabled ? "true" : "false");
        if (enabled)
            toolManager.createTool(it.key());
        else
            toolManager.disableTool(it->Name);

        // 热键
        for (const auto& hotkey : it->HotkeyList)
        {
            QString name = QString("hotkey:%1:%2").arg(it->Name).arg(hotkey.Name);
            QString hotkeyValue = loadConfigFromDB(name, "");
            HotkeyInfo hotkeyInfo{hotkeyValue, false, 0};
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

bool Settings::saveConfig(const QString &key, const QString &value) const
{
    if (saveConfigToDB(key, value))
    {
        mConfig->insert(key, value);
        return true;
    }
    return false;
}

bool Settings::registerHotkey(const QString &key, const QKeySequence &keySequence)
{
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
    mHotkeyManager->unregisterHotkey(id);
    (*mHotkeyMap)[key].id = 0;
    (*mHotkeyMap)[key].sign = false;
    (*mHotkeyMap)[key].key = "";
    mHotkeyIdMap->remove(id);
}

bool Settings::queryHotkeyState(const QString &key)
{
    if (!mHotkeyMap->contains(key))
        return false;
    return mHotkeyMap->value(key).sign;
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

    qDebug() << "Insert Data, Key:" << key << ", value:" << value;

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
    if (mToolWidget == nullptr)
    {
        mToolWidget = new SettingsWidget(this);
        connect(mToolWidget, SIGNAL(closed()), this, SLOT(toolWindowClosed()));
        connect(mToolWidget, SIGNAL(windowEvent(QString,QString)), this, SLOT(toolWindowEvent(QString,QString)));
        connect(mToolWidget, SIGNAL(toolActiveChanged()), this, SLOT(onToolActiveChanged()));
    }
    mToolWidget->show();
    mToolWidget->activateWindow();

    // 首次打开首选项时，按需弹出更新内容弹窗
    showUpdateDialogIfNeeded();
}

// 预热窗口：静默创建并离屏渲染一次，提前完成 SVG 插件加载、
// FreeType 字体引擎初始化与字形缓存构建，消除首次打开卡顿
void Settings::prewarmWindow()
{
    mToolWidget = new SettingsWidget(this);
    QPixmap pixmap(mToolWidget->size());
    mToolWidget->render(&pixmap);
    mToolWidget->close();
    mToolWidget->deleteLater();
    mToolWidget = nullptr;
}

void Settings::onHotkeyPressed(int id)
{
    QStringList infos = mHotkeyIdMap->value(id).split(":");
    qDebug() << QString("id: %1, tool: %2, enevt: %3").arg(id).arg(infos[1]).arg(infos[2]).toUtf8().constData();
    ToolModel *tool = ToolManager::instance().getCreatedTool(infos[1]);
    if (tool != nullptr)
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

// 发起更新检查请求
void Settings::sendCheckRequest(bool isAuto)
{
    qInfo() << (isAuto ? "自动" : "手动") << "检查更新...";
    QNetworkRequest request(QString(GITHUB_API_URL));

    // 设置 User-Agent & Accept 头
    request.setHeader(QNetworkRequest::UserAgentHeader, "LazyDogTools");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/vnd.github.v3+json");

    QNetworkReply *reply = mNetworkManager->get(request);
    reply->setProperty("isAuto", isAuto);  // 标记请求类型，响应时据此区分通知逻辑
    connect(reply, SIGNAL(finished()), this, SLOT(onUpdateReplyed()));
}

void Settings::onUpdateReplyed()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;

    // 读取请求类型标记（自动/主动），据此区分通知逻辑
    const bool isAuto = reply->property("isAuto").toBool();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError)
    {
        qWarning() << "更新检查失败:" << reply->errorString();
        if (!isAuto)  // 仅主动检测通知失败
            TrayManager::instance().showMessage("检查更新", "检查更新失败, 请检查网络然后稍后重试。");
        return;
    }

    // 读取响应数据
    QByteArray data = reply->readAll();
    QJsonDocument doc = QJsonDocument::fromJson(data);
    if (doc.isNull())
    {
        qWarning() << "更新检查失败: 无效的更新信息格式";
        if (!isAuto)
            TrayManager::instance().showMessage("检查更新", "更新检查失败: 无有效的更新信息");
        return;
    }

    QJsonObject obj = doc.object();
    QString latestVersion;
    QString updateFileUrl;
    QString changelog;

    // 解析 GitHub API 响应
    latestVersion = obj["tag_name"].toString().replace("v", "");
    // 优先获取 assets 中的 zip 文件下载链接，并尝试从文件名提取更准确的版本号
    const QJsonValue assetsValue = obj.value("assets");
    if (assetsValue.isArray()) {
        const QJsonArray assets = assetsValue.toArray();
        for (int i = 0; i < assets.size(); ++i) {
            const QJsonObject asset = assets.at(i).toObject();
            const QString name = asset.value("name").toString();
            if (name.endsWith(".zip")) {
                updateFileUrl = asset.value("browser_download_url").toString();
                // 从文件名提取版本：LazyDogTools_v0.0.5.Beta.zip -> 0.0.5.Beta
                // 文件名版本比 tag_name 更准确（tag 可能与实际发布版本不一致）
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
    changelog = obj.value("body").toString();

    qDebug() << "更新信息:";
    qDebug() << "版本:" << latestVersion;
    qDebug() << "下载链接:" << updateFileUrl;

    // 比较版本号
    if (!checkVersion(latestVersion))
    {
        qInfo() << "当前已是最新版本。";
        if (!isAuto)  // 仅主动检测通知"已是最新版本"
            TrayManager::instance().showMessage("检查更新", "当前已是最新版本。");
        return;
    }

    qInfo() << "发现新版本:" << latestVersion;

    // 已有更新正在下载或已就绪，忽略本次检查结果，避免重置状态重复下载
    if (mUpdateState == UpdateDownloading || mUpdateState == UpdateReady) {
        qInfo() << "已有更新进行中，忽略本次检查结果";
        return;
    }

    // 记录更新状态
    mUpdateVersion = latestVersion;
    mUpdateUrl = updateFileUrl;
    mUpdateChangelog = changelog;
    mUpdateState = UpdateAvailable;
    emit updateStateChanged();

    if (isAuto)
    {
        // 自动检测：开启自动下载则静默下载，否则托盘通知
        if (mConfig->value("自动下载", "false") == "true") {
            downloadUpPack(updateFileUrl, true);
        } else {
            // 自动检测到新版本但未开自动下载：标记待弹窗（打开首选项时提示下载）
            mPendingUpdateDialog = true;
            TrayManager::instance().showMessage("发现新版本",
                QString("发现新版本 v%1，请到“首选项”中更新").arg(latestVersion));
        }
    }
    else
    {
        // 主动检测：立即弹更新内容弹窗，用户确认后开始下载
        if (showUpdateDialog("发现新版本", "立即下载", true)) {
            downloadLatestUpdate();
        }
    }
}

void Settings::downloadLatestUpdate()
{
    downloadUpPack(mUpdateUrl, false);
}

void Settings::downloadUpPack(const QString &downloadUrl, bool silent)
{
    qInfo() << "开始下载更新包";
    mUpdateState = UpdateDownloading;
    emit updateStateChanged();

    if (!silent)
        TrayManager::instance().showMessage("检查更新", "开始下载更新包,在更新就绪后会通知您。");

    QNetworkRequest request(downloadUrl);
    QNetworkReply *reply = mNetworkManager->get(request);
    reply->setProperty("silent", silent);
    connect(reply, SIGNAL(finished()), this, SLOT(onDownloadFinished()));
}

void Settings::onDownloadFinished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply) return;

    const bool silent = reply->property("silent").toBool();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError)
    {
        qWarning() << "下载更新包失败:" << reply->errorString();
        mUpdateState = UpdateAvailable;  // 恢复为可下载状态
        emit updateStateChanged();
        if (!silent)
            TrayManager::instance().showMessage("检查更新", "下载更新包失败, 请检查网络然后稍后重试。");
        return;
    }

    QString filePath = QCoreApplication::applicationDirPath() + "/update.zip";
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly))
    {
        qWarning() << "无法打开文件:" << filePath;
        mUpdateState = UpdateAvailable;
        emit updateStateChanged();
        if (!silent)
            TrayManager::instance().showMessage("检查更新", "无法打开文件:" + filePath);
        return;
    }

    file.write(reply->readAll());
    file.close();

    qInfo() << "更新包下载完成:" << filePath;

    // 解压更新包到 update/ 目录
    if (!prepareUpdate(filePath)) {
        mUpdateState = UpdateAvailable;
        emit updateStateChanged();
        if (!silent)
            TrayManager::instance().showMessage("检查更新", "解压更新包失败");
        return;
    }

    // 更新就绪
    mUpdateState = UpdateReady;
    emit updateStateChanged();

    // 持久化版本号和更新日志，供重启后读取
    QFile versionFile(QDir(UPDATE_DIR).absoluteFilePath("version.txt"));
    if (versionFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        versionFile.write(mUpdateVersion.toUtf8());
        versionFile.close();
    }
    QFile changelogFile(QDir(UPDATE_DIR).absoluteFilePath("changelog.md"));
    if (changelogFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        changelogFile.write(mUpdateChangelog.toUtf8());
        changelogFile.close();
    }

    if (silent) {
        // 自动下载完成：标记待弹窗（打开首选项时提示安装）
        mPendingUpdateDialog = true;
        TrayManager::instance().showMessage("更新就绪",
            QString("新版本 v%1 已下载完成，请到“首选项”中安装").arg(mUpdateVersion));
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
        int current = currentParts[i].toInt();
        int remote = remoteParts[i].toInt();

        if (remote > current) return true;
        if (remote < current) return false;
    }

    return false;
}

// 更新程序，将当前目录下所有文件和文件夹copy到父目录
bool Settings::updateApp()
{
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
        UAC::runArguments("-clear", true, appPath);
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
        if (fileName == "version.txt" || fileName == "changelog.md")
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
                    qWarning() << "无法删除目标文件:" << targetPath;
                    return false;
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
    QDir tempDirObj(UPDATE_DIR);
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
            QDir().mkpath(DIR_DB);
            QFile markerFile(QDir(DIR_DB).absoluteFilePath("update_complete.txt"));
            if (markerFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                markerFile.write(version.toUtf8());
                markerFile.write("\n");
                markerFile.write(changelog.toUtf8());
                markerFile.close();
            }
        }

        tempDirObj.removeRecursively();
    }

    qInfo() << "更新完成,当前版本:" << CURRENT_VERSION;
}

bool Settings::inflateData(const QByteArray &compressedData, QByteArray &uncompressedData)
{
    if (compressedData.isEmpty()) {
        return false;
    }

    z_stream strm;
    static const int CHUNK_SIZE = 1024;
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
        if (ret < 0) {
            inflateEnd(&strm);
            return false;
        }

        uncompressedData.append(out, CHUNK_SIZE - strm.avail_out);
    } while (strm.avail_out == 0);

    inflateEnd(&strm);
    return true;
}

bool Settings::extractZip(const QString &zipFile, const QString &targetDir)
{
    QFile file(zipFile);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "无法打开更新包文件";
        return false;
    }

    QByteArray data = file.readAll();
    file.close();

    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);

    // 读取 ZIP 文件头
    while (buffer.pos() < buffer.size()) {
        // ZIP 文件头标识
        char signature[4];
        if (buffer.read(signature, 4) != 4) break;

        // 检查是否是文件头标识 (0x04034b50)
        if (signature[0] != 0x50 || signature[1] != 0x4B || 
            signature[2] != 0x03 || signature[3] != 0x04) {
            break;
        }

        // 读取文件头信息
        quint16 version, flags, method, modTime, modDate;
        quint32 crc, compSize, uncompSize;
        quint16 nameLen, extraLen;

        buffer.read((char*)&version, 2);
        buffer.read((char*)&flags, 2);
        buffer.read((char*)&method, 2);
        buffer.read((char*)&modTime, 2);
        buffer.read((char*)&modDate, 2);
        buffer.read((char*)&crc, 4);
        buffer.read((char*)&compSize, 4);
        buffer.read((char*)&uncompSize, 4);
        buffer.read((char*)&nameLen, 2);
        buffer.read((char*)&extraLen, 2);

        // 读取文件名
        QByteArray nameData = buffer.read(nameLen);
        QString fileName = QString::fromLocal8Bit(nameData);
        
        // 跳过额外字段
        buffer.skip(extraLen);

        // 读取压缩数据
        QByteArray compressedData = buffer.read(compSize);
        QByteArray uncompressedData;

        // 解压文件
        if (method == 0) {  // 存储
            uncompressedData = compressedData;
        } else if (method == 8) {  // DEFLATE
            if (!inflateData(compressedData, uncompressedData)) {
                qWarning() << "解压文件失败:" << fileName;
                continue;
            }
        } else {
            qWarning() << "不支持的压缩方法:" << method;
            continue;
        }

        // 创建目标文件
        QString filePath = targetDir + "/" + fileName;
        QFileInfo fileInfo(filePath);
        
        // 创建目录
        if (fileName.endsWith('/')) {
            QDir().mkpath(filePath);
            continue;
        }

        // 确保目标目录存在
        QDir().mkpath(fileInfo.absolutePath());

        // 写入文件
        QFile outFile(filePath);
        if (outFile.open(QIODevice::WriteOnly)) {
            outFile.write(uncompressedData);
            outFile.close();
        } else {
            qWarning() << "无法写入文件:" << filePath;
        }
    }

    return true;
}

// 解压更新包到 update/ 目录（供安装使用）
bool Settings::prepareUpdate(const QString &zipFilePath)
{
    qInfo() << "准备更新包";
    QDir tempDirObj(UPDATE_DIR);
    if (tempDirObj.exists()) {
        tempDirObj.removeRecursively();
    }
    QDir().mkpath(UPDATE_DIR);

    if (!extractZip(zipFilePath, UPDATE_DIR)) {
        qWarning() << "解压更新包失败";
        return false;
    }
    qInfo() << "解压更新包完成";

    QFile::remove(zipFilePath);
    return true;
}

// 安装已就绪的更新（点击"立即安装"或重启后自动提示）
void Settings::installReadyUpdate()
{
    if (showMessage(mToolWidget == nullptr ? nullptr : mToolWidget,
        "更新就绪", QString("新版本 v%1 已就绪，是否立即重启更新？").arg(mUpdateVersion),
        MessageType::Info, Qt::PlainText, "立即重启", "稍后重启") == QDialog::Accepted)
    {
        doInstallUpdate();
    }
    // 稍后重启：保持 UpdateReady 状态，下次重启时自动提示
}

// 实际执行更新安装（不弹确认）
void Settings::doInstallUpdate()
{
    QDir tempDirObj(UPDATE_DIR);
    QString appPath = QDir::toNativeSeparators(tempDirObj.absoluteFilePath(APPLICATION_NAME));
    UAC::runArguments("-update", true, appPath);
    QCoreApplication::quit();
}

// 检测是否有上次未安装的更新（重启后自动提示安装）
void Settings::checkPendingUpdate()
{
    QDir updateDir(UPDATE_DIR);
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
        if (showUpdateDialog("发现新版本", "立即下载", true)) {
            downloadLatestUpdate();
        }
    } else if (mUpdateState == UpdateReady) {
        // 新版本已就绪：提示安装（点"立即安装"直接安装，不再二次确认）
        if (showUpdateDialog("更新就绪", "立即安装", true)) {
            doInstallUpdate();
        }
    }
}

// 更新完成后展示更新内容弹窗（"立即体验"）
void Settings::showUpdateCompleteDialogIfNeeded()
{
    QFile markerFile(QDir(DIR_DB).absoluteFilePath("update_complete.txt"));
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

    showUpdateDialog("更新完成", "立即体验", false);
}

// 显示更新内容弹窗，返回用户是否点击了主按钮（actionText）
bool Settings::showUpdateDialog(const QString &title, const QString &actionText, bool allowLater)
{
    QDialog dialog(mToolWidget);
    dialog.setWindowTitle(title);
    dialog.setFixedSize(480, 400);
    dialog.setStyleSheet(
        QString("QDialog { background-color: %1; }"
                "QTextBrowser { background-color: %2; border: 1px solid %3; border-radius: %4px; }")
            .arg(COLOR_BG_WIDGET)
            .arg(COLOR_BG_CARD)
            .arg(COLOR_BORDER_DARK)
            .arg(RADIUS_MEDIUM)
    );

    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 16, 20, 16);
    layout->setSpacing(12);

    // 版本标题
    QLabel *versionLabel = new QLabel(QString("新版本 v%1").arg(mUpdateVersion), &dialog);
    versionLabel->setStyleSheet("font-size: 16px; font-weight: bold;");
    layout->addWidget(versionLabel);

    // 更新日志
    QTextBrowser *browser = new QTextBrowser(&dialog);
    browser->setOpenExternalLinks(true);
    if (mUpdateChangelog.isEmpty()) {
        browser->setPlainText("本次更新未提供更新日志。");
    } else {
        browser->setMarkdown(mUpdateChangelog);
    }
    layout->addWidget(browser, 1);

    // 按钮
    QHBoxLayout *btnLayout = new QHBoxLayout();
    btnLayout->addStretch(1);
    if (allowLater) {
        MacStyleButton *laterBtn = new MacStyleButton("稍后", &dialog);
        connect(laterBtn, &QPushButton::clicked, &dialog, &QDialog::reject);
        btnLayout->addWidget(laterBtn);
    }
    MacStyleButton *actionBtn = new MacStyleButton(actionText, &dialog);
    actionBtn->setNormalColorBlue(true);
    connect(actionBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    btnLayout->addWidget(actionBtn);
    layout->addLayout(btnLayout);

    return dialog.exec() == QDialog::Accepted;
}
    
