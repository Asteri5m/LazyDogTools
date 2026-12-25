#ifndef SETTINGS_H
#define SETTINGS_H

/**
 * @file Settings.h
 * @author Asteri5m
 * @date 2025-02-07 20:23:46
 * @brief 全局设置、热键监听及事件响应
 */

#include "ToolManager.h"
#include "HotkeyManager.h"
#include <QSqlDatabase>
#include <QDir>
#include <QList>
#include <QStringList>
#include <QNetworkAccessManager>
#include <QElapsedTimer>
#include <QFile>
#include <QtZlib/zlib.h>
#include <QBuffer>
#include "utils/Constants.h"

class QTimer;
class QNetworkReply;

struct HotkeyInfo
{
    QString key;    // 热键值
    bool    sign;   // 是否注册成功
    int     id;     // Map ID
};

typedef QMap<QString, HotkeyInfo> HotkeyMap;
typedef QMap<int, QString> HotkeyIdMap;

class Settings : public ToolModel
{
    Q_OBJECT
    Q_PROPERTY(int updateState READ updateState NOTIFY updateStateChanged)
    Q_PROPERTY(QString updateVersion READ updateVersion NOTIFY updateStateChanged)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString buildDate READ buildDate CONSTANT)
    Q_PROPERTY(qreal updateProgress READ updateProgress NOTIFY updateProgressChanged)
    Q_PROPERTY(qint64 updateDownloaded READ updateDownloaded NOTIFY updateProgressChanged)
    Q_PROPERTY(qint64 updateTotalSize READ updateTotalSize NOTIFY updateProgressChanged)
    Q_PROPERTY(QString updateSourceName READ updateSourceName NOTIFY updateProgressChanged)

public:
    // 更新状态
    enum UpdateState {
        NoUpdate = 0,        // 无更新
        UpdateAvailable,     // 检测到新版本，可下载
        UpdateDownloading,   // 正在下载
        UpdateReady,         // 下载并解压就绪，可安装
    };
    Q_ENUM(UpdateState)

    Settings(QObject *parent=nullptr);
    ~Settings();
    // 数据查询存储接口
    Q_INVOKABLE QString loadConfig(const QString& key) const;
    Q_INVOKABLE bool saveConfig(const QString& key, const QString& value);
    Q_INVOKABLE bool registerHotkey(const QString& key, const QKeySequence &keySequence);
    Q_INVOKABLE void unregisterHotkey(const QString& key);
    Q_INVOKABLE bool queryHotkeyState(const QString& key);
    Q_INVOKABLE bool isHotkeyConflict(const QString& key);   // 热键已设置但注册失败（冲突）

    // 平台操作（供 QML 调用）
    Q_INVOKABLE bool setApplicationStartup(bool enabled);   // 开机自启动
    Q_INVOKABLE QString logDirPath() const;                  // 日志目录绝对路径
    Q_INVOKABLE QString readTextFile(const QString &filePath) const;  // 读取文本文件内容

    // 更新相关
    Q_INVOKABLE void checkForUpdates();       // 主动检测更新（手动点击）
    Q_INVOKABLE void autoCheckForUpdates();   // 自动检测更新（启动/定时）
    Q_INVOKABLE void applyUpdateTimer();      // 根据配置应用/刷新定时检测
    Q_INVOKABLE void downloadLatestUpdate();  // 下载最新更新（点击"立即下载"）
    Q_INVOKABLE void installReadyUpdate();    // 安装就绪的更新（点击"立即安装"）
    Q_INVOKABLE bool checkVersion(const QString &remoteVersion);
    static bool updateApp();
    static bool copyDirectory(const QString &sourceDirPath, const QString &targetDirPath);
    static void clearUpdate();

    // 版本信息（供界面显示，统一来源于 Constants.h）
    QString currentVersion() const { return QStringLiteral(CURRENT_VERSION); }
    QString buildDate() const { return QStringLiteral(BUILD_DATE); }

    // 更新状态查询
    UpdateState updateState() const { return mUpdateState; }
    QString updateVersion() const { return mUpdateVersion; }
    Q_INVOKABLE QString updateChangelog() const { return mUpdateChangelog; }
    qreal updateProgress() const { return mUpdateProgress; }
    qint64 updateDownloaded() const { return mDownloadedBytes; }
    qint64 updateTotalSize() const { return mUpdateTotalSize; }
    QString updateSourceName() const { return mUpdateSourceName; }
    // 直接执行安装（QML 确认后调用，不弹确认框）
    Q_INVOKABLE void doInstallUpdate();

    // 打开首选项时按需弹出更新内容弹窗（检测到新版本/更新就绪时提示）
    void showUpdateDialogIfNeeded();
    // 更新完成后展示更新内容弹窗（"立即体验"）
    void showUpdateCompleteDialogIfNeeded();

private:
    QDir mdbDir;
    QString mdbName;
    QSqlDatabase mdb;
    HotkeyManager *mHotkeyManager;
    HotkeyMap *mHotkeyMap;
    HotkeyIdMap *mHotkeyIdMap;
    Config *mConfig;

    QNetworkAccessManager *mNetworkManager;
    QTimer *mUpdateTimer;       // 定时检测更新

    // 更新状态
    UpdateState mUpdateState = NoUpdate;
    QString mUpdateVersion;
    QString mUpdateChangelog;
    bool mPendingUpdateDialog = false;  // 有待在打开首选项时弹出的更新提示

    // 更新检查：静态清单多源并发探测（含国内加速源）+ GitHub API 兜底
    bool mCheckIsAuto = false;
    bool mManifestResolved = false;
    QList<QNetworkReply*> mManifestReplies;
    bool mManifestHasFallback = false;
    QString mManifestFallbackVersion;
    QString mManifestFallbackChangelog;
    QStringList mManifestFallbackMirrors;
    QString mManifestFallbackSha256;
    qint64 mManifestFallbackSize = 0;
    QStringList mUpdateMirrors;
    QString mUpdateSha256;
    qint64 mUpdateExpectedSize = 0;

    // 更新下载：镜像轮询、断点续传与进度
    int mDownloadMirrorIndex = 0;
    int mDownloadRound = 0;
    bool mDownloadSilent = false;
    QNetworkReply *mDownloadReply = nullptr;
    QFile mDownloadFile;
    qint64 mDownloadResumeOffset = 0;
    qint64 mDownloadedBytes = 0;
    qint64 mUpdateTotalSize = 0;
    qreal mUpdateProgress = 0.0;
    QString mUpdateSourceName;
    QElapsedTimer mProgressTimer;

    // 更新相关
    void sendCheckRequest(bool isAuto);
    void sendManifestRequest(bool isAuto);
    void cancelManifestRequests();
    void sendGitHubApiRequest(bool isAuto);
    void processUpdateInfo(bool isAuto, const QString &version, const QStringList &mirrors,
                           const QString &changelog, qint64 expectedSize, const QString &sha256);
    void downloadUpPack(bool silent);
    void startDownloadAttempt();
    bool ensureDownloadFileOpen(QNetworkReply *reply);
    void failoverDownload(const QString &error);
    bool verifyDownloadedFile(QString &error);
    static QString downloadPartPath();
    static QString downloadPartMetaPath();
    void saveDownloadMeta() const;
    bool downloadPartMatches(const QString &version, qint64 expectedSize, const QString &sha256) const;
    static void removeDownloadPartFiles();
    bool prepareUpdate(const QString &zipFilePath);
    void checkPendingUpdate();
    bool showUpdateDialog(const QString &title, const QString &actionText, bool allowLater);  // 显示更新内容弹窗
    bool extractZip(const QString &zipFile, const QString &targetDir);
    bool inflateData(const QByteArray &compressedData, QByteArray &uncompressedData);
    // 工具启用/禁用时同步注册/注销其全局热键
    void updateToolHotkeys(const QString &toolName, bool enabled);

    // 数据库相关操作
    bool initializeDatabase();
    QString loadConfigFromDB(const QString& key, const QString& defaultValue = QString()) const;
    bool saveConfigToDB(const QString& key, const QString& value) const;

signals:
    void toolActiveChanged();
    void updateCheckFailed(const QString &error);
    void updateAvailable(const QString &newVersion, const QString &downloadUrl, const QString &changelog);
    void noUpdateAvailable();
    void updateStateChanged();  // 更新状态变化（通知界面联动）
    void updateProgressChanged();  // 下载进度/来源变化（通知界面联动）

    // 供 QML 弹窗的请求信号（替代原 Widgets 弹窗）
    void updateDialogRequested(const QString &title, const QString &version, const QString &changelog,
                               const QString &actionText, bool allowLater);
    void updateCompleteRequested(const QString &version, const QString &changelog);

    // 设置修改后通知（供日志/联动刷新）
    void configChanged(const QString &key, const QString &value);

public slots:
    void showWindow();
    void prewarmWindow();

private slots:
    void onHotkeyPressed(int);
    void onToolActiveChanged();
    void onUpdateReplyed();
    void onManifestReplyed();
    void onDownloadMetaDataChanged();
    void onDownloadReadyRead();
    void onDownloadFinished();
};

#endif // SETTINGS_H
