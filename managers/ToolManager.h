#ifndef TOOLMANAGER_H
#define TOOLMANAGER_H

/**
 * @file ToolManager.h
 * @author Asteri5m
 * @date 2025-02-07 18:09:32
 * @brief 工具管理器，单例
 */

#include "models/ToolModel.h"
#include <QMap>
#include <QObject>


struct ToolHotkey {
    QString Name;         // 热键名
    QString Description;  // 热键说明
};

struct ToolInfo {
    QString Name;
    QString IconPath;
    QString Description;
    QList<ToolHotkey> HotkeyList;
    bool enabled;
};

template <typename ToolType>
using ToolFactory = std::function<ToolType*()>;

typedef QMap<QString, ToolInfo> ToolInfoMap;
typedef QMap<QString, std::function<ToolModel*()>> ToolFactories;
typedef QMap<QString, ToolModel*> CreatedToolsMap;  // 已创建的工具映射

class ToolManager : public QObject
{
    Q_OBJECT
public:
    ToolManager();
    static ToolManager& instance();

    // ============ QML 后端接口 ============
    Q_INVOKABLE QStringList toolIds() const;          // 所有工具 ID 列表
    Q_INVOKABLE QString toolName(const QString &toolID) const;
    Q_INVOKABLE QString toolIcon(const QString &toolID) const;
    Q_INVOKABLE QString toolDescription(const QString &toolID) const;
    Q_INVOKABLE bool toolEnabled(const QString &toolID) const;
    Q_INVOKABLE void enableTool(const QString &toolID);
    Q_INVOKABLE void disableTool(const QString &toolID);
    Q_INVOKABLE void showTool(const QString &toolID);   // 跳转并展示工具窗口
    Q_INVOKABLE QStringList toolHotkeyNames(const QString &toolID) const;
    Q_INVOKABLE QStringList toolHotkeyDescriptions(const QString &toolID) const;

    // 创建工具
    ToolModel* createTool(const QString& toolID);

    // 强制创建工具（忽略启用状态，用于核心工具作为 QML 单例时始终存在）
    ToolModel* ensureCreated(const QString& toolID);

    // 获取工具信息
    const ToolInfoMap &getAllTools() const;
    const ToolInfo &getToolInfo(const QString &toolID);

    // 获取已创建的工具
    ToolModel* getCreatedTool(const QString& toolID) const;

    // 注册工具
    template <typename ToolType>
    void registerTool(const QString& toolID, const ToolInfo& info, ToolFactory<ToolType> factoryMethod)
    {
        if (!mToolInfoMap.contains(toolID))
            mToolOrder.append(toolID);
        mToolInfoMap[toolID] = info;
        mToolFactories[toolID] = [factoryMethod]() -> ToolModel* { return factoryMethod(); };
    }

signals:
    // 工具启用/禁用变化（QML 刷新应用列表与托盘）
    void toolStateChanged();

private:
    ToolInfoMap mToolInfoMap;  // 工具信息
    QStringList mToolOrder;    // 工具注册顺序（决定应用列表/托盘菜单显示顺序）
    ToolFactories mToolFactories;  // 工厂函数
    CreatedToolsMap mCreatedTools;  // 已创建的工具对象
};

#endif // TOOLMANAGER_H
