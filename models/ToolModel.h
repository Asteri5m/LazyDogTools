#ifndef TOOLMODEL_H
#define TOOLMODEL_H

/**
 * @file ToolModel.h
 * @author Asteri5m
 * @date 2025-02-07 17:28:58
 * @brief 工具的模版，建议所有的工具都继承此类
 */

#include <QObject>
#include <QKeySequence>

typedef std::function<void()> Function;

struct TrayItem {
    QString     Name;     // 条目名，在菜单中显示
    QString     Icon;     // 图标路径
    Function    Func;     // 回调函数
};

// 菜单栏条目，菜单名:关联函数
typedef QList<TrayItem> TrayList;
// 配置 key：value
typedef QMap<QString, QString> Config;

class ToolModel : public QObject {
    Q_OBJECT

public:
    explicit ToolModel(QObject *parent = nullptr);
    ~ToolModel();

    // 获取数据接口
    TrayList*   getTray();

    // 修改数据接口
    void setTray(TrayList*  tray);

public slots:
    virtual void showWindow();
    virtual void toolWindowClosed();
    virtual void toolWindowEvent(const QString &type, const QString &context);
    virtual void hotKeyEvent(const QString &event);
    // 工具启用/禁用生命周期：启动或停止后台服务
    virtual void activate();
    virtual void deactivate();

signals:
    // 请求展示工具窗口（QML 侧响应，替代 Widgets 窗口）
    void showWindowRequested();
    // 请求关闭/隐藏工具窗口（工具停用时由 QML 侧响应）
    void hideWindowRequested();
    // 工具窗口关闭
    void closed();

private:
    TrayList*   mTray;          // 托盘菜单项
};

#endif // TOOLMODEL_H
