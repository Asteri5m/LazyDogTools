/**
 * @file AudioHelper.cpp
 * @author Asteri5m
 * @date 2025-02-08 0:11:12
 * @brief 音频助手，主要功能为根据预设切换音频设备
 */

#include <QMetaEnum>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QSet>
#include <QThreadPool>
#include <functional>
#include "AudioHelper.h"
#include "AudioDatabase.h"
#include "IconProvider.h"
#include "managers/TrayManager.h"
#include "AudioManager.h"

namespace {

class TaskIconPreloadRunnable : public QRunnable
{
public:
    TaskIconPreloadRunnable(const QStringList &paths, const QSize &target,
                            std::function<void()> finished)
        : m_paths(paths), m_target(target), m_finished(std::move(finished))
    {
    }

    void run() override
    {
        IconCache::preload(m_paths, m_target);
        if (m_finished)
            m_finished();
    }

private:
    QStringList m_paths;
    QSize m_target;
    std::function<void()> m_finished;
};

} // namespace

AudioHelper::AudioHelper(QObject *parent)
    : ToolModel{ parent }
    , mDatabase(new AudioDatabase(this))
    , mRelatedList(new RelatedList)
    , mIgnoreMap(new IgnoreMap)
    , mServer(new AudioHelperServer(mRelatedList, mIgnoreMap))
    , mConfig(new Config)
    , mModeMap(new QMap<QString, AudioHelperServer::Mode>)
    , mSceneMap(new QMap<QString, AudioHelperServer::Scene>)
{
    mModeMap->insert("进程模式", AudioHelperServer::Process);
    mModeMap->insert("窗口模式", AudioHelperServer::Windows);
    mModeMap->insert("智能模式", AudioHelperServer::Smart);

    mSceneMap->insert("游戏场景", AudioHelperServer::Entertainment);
    mSceneMap->insert("影音场景", AudioHelperServer::Audiovisual);
    mSceneMap->insert("普通场景", AudioHelperServer::Normal);

    // 默认配置
    mConfig->insert("切换时通知", "true");
    mConfig->insert("过滤系统项", "true");
    mConfig->insert("过滤重复项", "true");
    mConfig->insert("任务模式", "窗口模式");
    mConfig->insert("场景识别", "普通场景");

    // 从数据库读取并更新配置
    for (auto it = mConfig->begin(); it != mConfig->end(); ++it)
    {
        (*mConfig)[it.key()] = mDatabase->queryConfig(it.key(), it.value());
    }

    // 从数据库读取关联任务数据
    mDatabase->queryItems("", "", mRelatedList);
    qDebug() << "Loading related data:" << mRelatedList->length();

    // 校验关联数据：音频设备会发生变化,id会自动变化，设备会插拔
    checkRelateds();

    mServer->setNotify(mConfig->value("切换时通知") == "true");
    mServer->setMode(mModeMap->value(mConfig->value("任务模式")));
    mServer->setScene(mSceneMap->value(mConfig->value("场景识别")));

    mAutoSwitchCount = mDatabase->queryConfig("自动切换次数", "0").toInt();
    connect(mServer, &AudioHelperServer::deviceSwitched,
            this, &AudioHelper::onDeviceSwitched, Qt::QueuedConnection);
}

void AudioHelper::onDeviceSwitched()
{
    ++mAutoSwitchCount;
    mDatabase->saveConfig("自动切换次数", QString::number(mAutoSwitchCount));
    emit autoSwitchCountChanged();
}

AudioHelper::~AudioHelper()
{
    delete mServer;
    delete mDatabase;
    delete mRelatedList;
    delete mConfig;
    delete mModeMap;
    delete mSceneMap;
}

void AudioHelper::showWindow()
{
    emit showWindowRequested();
}

void AudioHelper::activate()
{
    if (mActive)
        return;
    mActive = true;
    mServer->start();
    qInfo() << "音频助手后台服务已启动";
}

void AudioHelper::deactivate()
{
    if (mActive) {
        mActive = false;
        mServer->stop();
        qInfo() << "音频助手后台服务已停止";
    }
    // 停用工具时关闭已打开的音频助手窗口
    emit hideWindowRequested();
}

void AudioHelper::saveConfig(const QString &key, const QString &value)
{
    if (mDatabase->saveConfig(key, value))
    {
        (*mConfig)[key] = value;
        if (key == "任务模式")
            mServer->setMode(mModeMap->value(value));
        else if (key == "场景识别")
            mServer->setScene(mSceneMap->value(value));
        else if (key == "切换时通知")
            mServer->setNotify(value == "true");

        emit configChanged(key, value);
        return;
    }
    qWarning() << QString("save config %1(%2) to database failed").arg(key).arg(value);
}

void AudioHelper::hotKeyEvent(const QString &event)
{
    if (event == "切换模式")
        return nextMode();
    else if (event == "切换场景")
        return nextScene();
    else if (event == "锁定设备")
        return lockDevice();
    qWarning() << "未知快捷键:" << event;
}

// ============ QML 后端接口 ============

QString AudioHelper::queryConfig(const QString &key)
{
    return mConfig->value(key, QString());
}

void AudioHelper::setConfig(const QString &key, const QString &value)
{
    saveConfig(key, value);
}

int AudioHelper::relatedCount() const
{
    return mRelatedList->length();
}

QString AudioHelper::relatedName(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).taskInfo.name;
}

QString AudioHelper::relatedPath(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).taskInfo.path;
}

QString AudioHelper::relatedType(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).typeInfo.type;
}

QString AudioHelper::relatedTag(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).typeInfo.tag;
}

QString AudioHelper::relatedDeviceName(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).audioDeviceInfo.name;
}

QString AudioHelper::relatedDeviceId(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    return mRelatedList->at(index).audioDeviceInfo.id;
}

QString AudioHelper::relatedIconSource(int index) const
{
    if (index < 0 || index >= mRelatedList->length()) return QString();
    const QString path = mRelatedList->at(index).taskInfo.path;
    if (path.isEmpty()) return QString();
    return QString("image://icon/%1").arg(path);
}

bool AudioHelper::isDuplicate(const QString &taskPath)
{
    RelatedList queryList;
    mDatabase->queryItems("taskPath", taskPath, &queryList);
    return !queryList.isEmpty();
}

void AudioHelper::prepareTaskListAsync(int iconPx)
{
    QStringList paths;
    QSet<QString> seen;
    for (const RelatedItem &item : *mRelatedList) {
        const QString &path = item.taskInfo.path;
        if (path.isEmpty() || seen.contains(path))
            continue;
        seen.insert(path);
        paths.append(path);
    }

    const int px = qMax(1, iconPx);
    const QSize target(px, px);
    QPointer<AudioHelper> self(this);
    auto *runnable = new TaskIconPreloadRunnable(paths, target, [self]() {
        if (!self)
            return;
        QMetaObject::invokeMethod(self.data(), [self]() {
            if (self)
                emit self->taskListPrepared();
        }, Qt::QueuedConnection);
    });
    QThreadPool::globalInstance()->start(runnable);
}

QString AudioHelper::addRelated(const QString &taskName, const QString &taskPath,
                                const QString &type, const QString &deviceName,
                                const QString &deviceId)
{
    TypeInfo typeInfo{type, ""};
    TaskInfo taskInfo{taskName, taskPath, 0};
    AudioDeviceInfo audioDeviceInfo{deviceName, deviceId};
    RelatedItem relatedItem{0, taskInfo, typeInfo, audioDeviceInfo};

    if (!mDatabase->insertItem(relatedItem))
        return mDatabase->lastError();

    mRelatedList->append(relatedItem);
    emit relatedListChanged();
    return QString();
}

QString AudioHelper::removeRelated(int index)
{
    if (index < 0 || index >= mRelatedList->length())
        return "无效的索引";

    const RelatedItem relatedItem = mRelatedList->at(index);
    if (!mDatabase->deleteItem(relatedItem.id))
        return mDatabase->lastError();

    mRelatedList->removeAt(index);
    emit relatedListChanged();
    return QString();
}

QString AudioHelper::changeRelatedDevice(int index, const QString &deviceName, const QString &deviceId)
{
    if (index < 0 || index >= mRelatedList->length())
        return "无效的索引";

    RelatedItem &relatedItem = (*mRelatedList)[index];
    relatedItem.audioDeviceInfo.name = deviceName;
    relatedItem.audioDeviceInfo.id = deviceId;

    if (!mDatabase->updateItem(relatedItem))
        return mDatabase->lastError();

    emit relatedListChanged();
    return QString();
}

QString AudioHelper::setRelatedTag(int index, const QString &tag)
{
    if (index < 0 || index >= mRelatedList->length())
        return "无效的索引";

    RelatedItem &relatedItem = (*mRelatedList)[index];
    relatedItem.typeInfo.tag = tag;

    if (!mDatabase->updateItem(relatedItem))
        return mDatabase->lastError();

    emit relatedListChanged();
    return QString();
}

QStringList AudioHelper::deviceNames()
{
    QStringList names;
    AudioDeviceList deviceList;
    AudioManager::getAudioOutDeviceList(&deviceList);
    for (auto it = deviceList.constBegin(); it != deviceList.constEnd(); ++it)
        names.append(it.key());
    return names;
}

QString AudioHelper::deviceIdByName(const QString &name)
{
    AudioDeviceList deviceList;
    AudioManager::getAudioOutDeviceList(&deviceList);
    return deviceList.value(name);
}

QStringList AudioHelper::listDrives()
{
    QStringList drives;
    for (const QFileInfo &info : QDir::drives())
        drives.append(info.absoluteFilePath());
    return drives;
}

QStringList AudioHelper::listDirectory(const QString &path, bool *ok)
{
    QStringList entries;
    QDir dir(path);
    if (path.endsWith(":"))
        dir = QDir(path + "/");

    if (!dir.exists()) {
        if (ok) *ok = false;
        return entries;
    }

    dir.setSorting(QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    const QFileInfoList list = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
    for (const QFileInfo &info : list)
        entries.append(info.absoluteFilePath());

    if (ok) *ok = true;
    return entries;
}

bool AudioHelper::isDirectory(const QString &path)
{
    return QFileInfo(path).isDir();
}

// ============ 内部逻辑 ============

void AudioHelper::nextMode()
{
    QStringList modeString = {"进程模式", "窗口模式", "智能模式"};
    QMetaEnum metaEnum = QMetaEnum::fromType<AudioHelperServer::Mode>();
    AudioHelperServer::Mode mode = mServer->mode();
    int count = metaEnum.keyCount();
    saveConfig("任务模式", modeString[(mode + 1) % count]);
    TrayManager::instance().showMessage("任务模式", QString("当前模式已切换至:%1").arg(modeString[(mode + 1) % count]));
    qInfo() << "切换模式" << modeString[(mode + 1) % count];
}

void AudioHelper::nextScene()
{
    QStringList sceneString = {"普通场景", "游戏场景", "影音场景"};
    QMetaEnum metaEnum = QMetaEnum::fromType<AudioHelperServer::Scene>();
    AudioHelperServer::Scene scene = mServer->scene();
    int count = metaEnum.keyCount();
    saveConfig("场景识别", sceneString[(scene + 1) % count]);
    TrayManager::instance().showMessage("场景识别", QString("当前场景已切换至:%1").arg(sceneString[(scene + 1) % count]));
    qInfo() << "切换场景" << sceneString[(scene + 1) % count];
}

void AudioHelper::lockDevice()
{
    bool state = mServer->state();
    if (state)
        mServer->stop();
    else
        mServer->start();
    QString buf =  QString("设备已%1").arg(state ? "锁定" : "解除锁定");
    TrayManager::instance().showMessage("锁定设备", buf);
    qInfo() << buf.toUtf8().constData();
}

void AudioHelper::checkRelateds()
{
    // 获取当前的所有设备信息
    AudioDeviceList deviceList;
    AudioManager::getAudioOutDeviceList(&deviceList);
    QStringList nameList = deviceList.keys();
    QStringList idList = deviceList.values();
    QMap<QString, QString> idToName;
    QMap<QString, QString> changeDevice;
    for (auto it = deviceList.constBegin(); it != deviceList.constEnd(); ++it) {
        idToName[it.value()] = it.key();
    }

    for (auto item = mRelatedList->begin(); item != mRelatedList->end(); ++item)
    {
        AudioDeviceInfo *audioDeviceInfo = &(item->audioDeviceInfo);

        // 信息无误
        if (audioDeviceInfo->id == deviceList.value(audioDeviceInfo->name, "1"))
            continue;

        // 已经忽略，直接跳过
        if (mIgnoreMap->contains(audioDeviceInfo->id))
            continue;

        // id存在，说明名字变更，静默同步
        if (idList.contains(audioDeviceInfo->id))
        {
            audioDeviceInfo->name = idToName.value(audioDeviceInfo->id);
            if (!mDatabase->updateItem(*item))
                mIgnoreMap->insert(audioDeviceInfo->id, 3);
            continue;
        }

        // 名字存在，说明id变更，静默同步
        if (nameList.contains(audioDeviceInfo->name))
        {
            audioDeviceInfo->id = deviceList.value(audioDeviceInfo->name);
            if (!mDatabase->updateItem(*item))
                mIgnoreMap->insert(audioDeviceInfo->id, 3);
            continue;
        }

        // 设备离线：请求 QML 弹窗选择替换设备
        if (mIgnoreMap->value(audioDeviceInfo->id, 0) >= 10)
            continue;

        qWarning() << "设备离线:" << audioDeviceInfo->name;
        int index = item - mRelatedList->begin();
        emit offlineDeviceDetected(index, audioDeviceInfo->name, audioDeviceInfo->id);
    }
    qInfo() << "设备情况校验完成";
}

void AudioHelper::replaceOfflineDevice(int index, const QString &deviceName, const QString &deviceId)
{
    if (index < 0 || index >= mRelatedList->length())
        return;

    RelatedItem &item = (*mRelatedList)[index];
    item.audioDeviceInfo.name = deviceName;
    item.audioDeviceInfo.id = deviceId;
    if (!mDatabase->updateItem(item))
        qCritical() << "Failed to update item:" << mDatabase->lastError();
    else
        emit relatedListChanged();
}

void AudioHelper::ignoreOfflineDevice(const QString &deviceId)
{
    mIgnoreMap->insert(deviceId, 10);
}
