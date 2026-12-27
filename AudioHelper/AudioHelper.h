#ifndef AUDIOHELPER_H
#define AUDIOHELPER_H

/**
 * @file AudioHelper.h
 * @author Asteri5m
 * @date 2025-02-08 0:11:12
 * @brief 音频助手，主要功能为根据预设切换音频设备
 *
 * 同时作为 QML 后端的门面：暴露配置读写、关联项增删改查、设备列表查询
 * 等能力给 QML 界面。
 */

#include "models/ToolModel.h"
#include "AudioHelperServer.h"
#include "AudioDatabase.h"

class AudioHelper : public ToolModel
{
    Q_OBJECT
    Q_PROPERTY(int autoSwitchCount READ autoSwitchCount NOTIFY autoSwitchCountChanged)
public:
    AudioHelper(QObject *parent=nullptr);
    ~AudioHelper();

    int autoSwitchCount() const { return mAutoSwitchCount; }

    RelatedList *mRelatedList;
    IgnoreMap *mIgnoreMap;

public slots:
    void showWindow() override;
    void activate() override;
    void deactivate() override;
    void saveConfig(const QString &key, const QString &value);
    void hotKeyEvent(const QString &event) override;

    // ============ QML 后端接口 ============

    // 配置
    Q_INVOKABLE QString queryConfig(const QString &key);
    Q_INVOKABLE void setConfig(const QString &key, const QString &value);

    // 关联项管理
    Q_INVOKABLE int relatedCount() const;
    Q_INVOKABLE QString relatedName(int index) const;
    Q_INVOKABLE QString relatedPath(int index) const;
    Q_INVOKABLE QString relatedType(int index) const;
    Q_INVOKABLE QString relatedTag(int index) const;
    Q_INVOKABLE QString relatedDeviceName(int index) const;
    Q_INVOKABLE QString relatedDeviceId(int index) const;
    // 关联项图标来源（真实文件/文件夹图标，image://icon/<path>）
    Q_INVOKABLE QString relatedIconSource(int index) const;

    // 关联项操作（返回错误信息，空串表示成功）
    Q_INVOKABLE QString addRelated(const QString &taskName, const QString &taskPath,
                                   const QString &type, const QString &deviceName,
                                   const QString &deviceId);
    Q_INVOKABLE QString removeRelated(int index);
    Q_INVOKABLE QString changeRelatedDevice(int index, const QString &deviceName, const QString &deviceId);
    Q_INVOKABLE QString setRelatedTag(int index, const QString &tag);

    // 检查是否已存在相同路径
    Q_INVOKABLE bool isDuplicate(const QString &taskPath);

    // 后台预加载任务列表图标，完成后发出 taskListPrepared
    Q_INVOKABLE void prepareTaskListAsync(int iconPx);

    // 设备列表（QML 侧获取可选设备）
    Q_INVOKABLE QStringList deviceNames();
    Q_INVOKABLE QString deviceIdByName(const QString &name);

    // 处理离线设备（QML 弹窗后回调）
    Q_INVOKABLE void replaceOfflineDevice(int index, const QString &deviceName, const QString &deviceId);
    Q_INVOKABLE void ignoreOfflineDevice(const QString &deviceId);

    // 磁盘/文件夹浏览（用于添加关联项时选择文件/文件夹）
    // 返回当前目录下的子项名称列表（目录在前，文件在后）
    Q_INVOKABLE QStringList listDirectory(const QString &path, bool *ok = nullptr);
    // 返回盘符列表（path 为空时）
    Q_INVOKABLE QStringList listDrives();
    // 判断给定路径是否为目录
    Q_INVOKABLE bool isDirectory(const QString &path);

signals:
    // 关联列表变化（QML 刷新列表）
    void relatedListChanged();
    // 任务列表图标等详细数据预加载完成（QML 从骨架屏切换到正式列表）
    void taskListPrepared();
    // 配置变化
    void configChanged(const QString &key, const QString &value);
    // 检测到设备离线，请求用户选择替换设备（QML 弹窗）
    void offlineDeviceDetected(int index, const QString &offlineName, const QString &offlineId);
    // 自动切换计数变化
    void autoSwitchCountChanged();

private slots:
    void onDeviceSwitched();

private:
    AudioHelperServer *mServer;
    AudioDatabase *mDatabase;
    Config *mConfig;
    QMap<QString, AudioHelperServer::Mode> *mModeMap;
    QMap<QString, AudioHelperServer::Scene> *mSceneMap;
    bool mActive = false;
    int mAutoSwitchCount = 0;

    void nextMode();
    void nextScene();
    void lockDevice();
    void checkRelateds();
};

#endif // AUDIOHELPER_H
