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
#include <QNetworkAccessManager>
#include <QtZlib/zlib.h>
#include <QBuffer>
#include "utils/Constants.h"

class QTimer;

struct HotkeyInfo
{
    QString key;    // 热键值
    bool    sign;   // 是否注册成功
    int     id;     // Map ID
};

typedef QMap<QString, HotkeyInfo> HotkeyMap;
typedef QMap<int, QString> HotkeyIdMap;

// 更新状态
enum UpdateState {
    NoUpdate = 0,        // 无更新
    UpdateAvailable,     // 检测到新版本，可下载
    UpdateDownloading,   // 正在下载
    UpdateReady,         // 下载并解压就绪，可安装
};

class Settings : public ToolModel
{
    Q_OBJECT
public:
    Settings(QObject *parent=nullptr);
    ~Settings();
    // 数据查询存储接口
    QString loadConfig(const QString& key) const;
    bool saveConfig(const QString& key, const QString& value) const;
    bool registerHotkey(const QString& key, const QKeySequence &keySequence);
    void unregisterHotkey(const QString& key);
    bool queryHotkeyState(const QString& key);

    // 更新相关
    void checkForUpdates();       // 主动检测更新（手动点击）
    void autoCheckForUpdates();   // 自动检测更新（启动/定时）
    void applyUpdateTimer();      // 根据配置应用/刷新定时检测
    void downloadLatestUpdate();  // 下载最新更新（点击"立即下载"）
    void installReadyUpdate();    // 安装就绪的更新（点击"立即安装"）
    bool checkVersion(const QString &remoteVersion);
    static bool updateApp();
    static bool copyDirectory(const QString &sourceDirPath, const QString &targetDirPath);
    static void clearUpdate();

    // 更新状态查询
    UpdateState updateState() const { return mUpdateState; }
    QString updateVersion() const { return mUpdateVersion; }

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
    QString mUpdateUrl;
    QString mUpdateChangelog;
    bool mPendingUpdateDialog = false;  // 有待在打开首选项时弹出的更新提示

    // 更新相关
    void sendCheckRequest(bool isAuto);
    void downloadUpPack(const QString& downloadUrl, bool silent);
    bool prepareUpdate(const QString &zipFilePath);
    void checkPendingUpdate();
    bool showUpdateDialog(const QString &title, const QString &actionText, bool allowLater);  // 显示更新内容弹窗
    void doInstallUpdate();  // 实际执行安装（不弹确认）
    bool extractZip(const QString &zipFile, const QString &targetDir);
    bool inflateData(const QByteArray &compressedData, QByteArray &uncompressedData);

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

public slots:
    void showWindow();
    void prewarmWindow();

private slots:
    void onHotkeyPressed(int);
    void onToolActiveChanged();
    void onUpdateReplyed();
    void onDownloadFinished();
};

#endif // SETTINGS_H
