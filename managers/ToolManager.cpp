/**
 * @file ToolManager.cpp
 * @author Asteri5m
 * @date 2025-02-07 18:09:32
 * @brief 工具管理器，单例
 */

#include "ToolManager.h"
#include <QDebug>

ToolManager::ToolManager() {}

ToolManager& ToolManager::instance()
{
    static ToolManager instance;
    return instance;
}

// ============ QML 后端接口 ============

QStringList ToolManager::toolIds() const
{
    QStringList ids;
    for (auto it = mToolInfoMap.constBegin(); it != mToolInfoMap.constEnd(); ++it)
        ids.append(it.key());
    return ids;
}

QString ToolManager::toolName(const QString &toolID) const
{
    return mToolInfoMap.value(toolID).Name;
}

QString ToolManager::toolIcon(const QString &toolID) const
{
    return mToolInfoMap.value(toolID).IconPath;
}

QString ToolManager::toolDescription(const QString &toolID) const
{
    return mToolInfoMap.value(toolID).Description;
}

bool ToolManager::toolEnabled(const QString &toolID) const
{
    return mToolInfoMap.value(toolID).enabled;
}

void ToolManager::showTool(const QString &toolID)
{
    ToolModel *tool = getCreatedTool(toolID);
    if (tool != nullptr && toolEnabled(toolID))
        tool->showWindow();
    else
        qWarning() << "工具未启用,无法打开:" << toolID;
}

QStringList ToolManager::toolHotkeyNames(const QString &toolID) const
{
    QStringList names;
    for (const ToolHotkey &hotkey : mToolInfoMap.value(toolID).HotkeyList)
        names.append(hotkey.Name);
    return names;
}

QStringList ToolManager::toolHotkeyDescriptions(const QString &toolID) const
{
    QStringList descs;
    for (const ToolHotkey &hotkey : mToolInfoMap.value(toolID).HotkeyList)
        descs.append(hotkey.Description);
    return descs;
}

// ============ 工具生命周期 ============

ToolModel* ToolManager::ensureCreated(const QString& toolID)
{
    // 已创建则直接返回
    if (mCreatedTools.contains(toolID))
        return mCreatedTools[toolID];

    // 忽略 enabled 状态，强制通过工厂创建
    if (mToolInfoMap.contains(toolID) && mToolFactories.contains(toolID))
    {
        qDebug() << "强制初始化工具:" << toolID;
        ToolModel* tool = mToolFactories[toolID]();
        mCreatedTools[toolID] = tool;
        // 仅在工具处于启用状态时启动后台服务
        if (tool && mToolInfoMap[toolID].enabled)
            tool->activate();
        return tool;
    }
    return nullptr;
}

ToolModel* ToolManager::createTool(const QString& toolID) 
{
    // 如果工具已经创建，则直接返回已有的实例
    if (mCreatedTools.contains(toolID)) 
        return mCreatedTools[toolID];

    // 否则，通过工厂函数创建新的工具实例
    if (mToolInfoMap.contains(toolID) && mToolInfoMap[toolID].enabled && mToolFactories.contains(toolID)) 
    {
        qDebug() << "初始化工具:" << toolID;
        ToolModel* tool = mToolFactories[toolID]();
        mCreatedTools[toolID] = tool;
        if (tool)
            tool->activate();
        return tool;
    }

    // 如果找不到对应的工具，返回 nullptr
    return nullptr;
}

const ToolInfo &ToolManager::getToolInfo(const QString &toolID)
{
    static ToolInfo defaultToolInfo;  // 用于返回时的默认 ToolInfo
    return mToolInfoMap.contains(toolID) ? mToolInfoMap[toolID] : defaultToolInfo;
}

const ToolInfoMap &ToolManager::getAllTools() const 
{
    return mToolInfoMap;
}

ToolModel* ToolManager::getCreatedTool(const QString& toolID) const 
{
    // 返回已创建的工具实例，如果没有找到则返回 nullptr
    return mCreatedTools.value(toolID, nullptr);
}

void ToolManager::disableTool(const QString& toolID) 
{
    if (!mToolInfoMap.contains(toolID))
        return;

    qInfo() << "禁用工具:" << toolID;
    mToolInfoMap[toolID].enabled = false;

    // 通知已创建的工具停用：停止后台服务并请求关闭窗口
    ToolModel *tool = mCreatedTools.value(toolID, nullptr);
    if (tool)
        tool->deactivate();

    emit toolStateChanged();
}

void ToolManager::enableTool(const QString &toolID)
{
    if (!mToolInfoMap.contains(toolID))
        return;

    qInfo() << "启用工具:" << toolID;
    mToolInfoMap[toolID].enabled = true;

    ToolModel *tool = createTool(toolID);
    if (tool)
        tool->activate();

    emit toolStateChanged();
}
