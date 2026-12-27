/**
 * @file LazyDogTools.cpp
 * @author Asteri5m
 * @date 2025-02-07 15:44:32
 * @brief 程序主类
 */

#include <QSysInfo>
#include <QApplication>
#include <QTimer>
#include <QElapsedTimer>
#include "LazyDogTools.h"
#include "managers/Settings.h"
#include "managers/TrayManager.h"
#include "managers/LogHandler.h"
#include "managers/ToolManager.h"
#include "AudioHelper/AudioHelper.h"
#include "BatteryHelper/BatteryHelper.h"
#include "WordHelper/WordHelper.h"

LazyDogTools::LazyDogTools(QObject *parent)
    :QObject{ parent }
{
    QElapsedTimer timer;
    timer.start();
    qInfo() << "程序启动";
    qDebug() << "操作系统:" << QSysInfo::productType() << QSysInfo::productVersion();
    qDebug() << "系统架构:" << QSysInfo::currentCpuArchitecture();
    qDebug() << "内核版本:" << QSysInfo::kernelVersion();

    // 注册工具
    initTools();

    // 初始化设置
    mSettings = new Settings(this);
    connect(mSettings, SIGNAL(toolActiveChanged()), this, SLOT(trayUpdate()));

    // 工具启用/禁用状态变化时刷新托盘（QML 应用页切换开关触发）
    connect(&ToolManager::instance(), SIGNAL(toolStateChanged()), this, SLOT(trayUpdate()));

    // 初始化托盘
    initTray();

    TrayManager::instance().showMessage("程序启动成功", "欢迎使用，您的工具已准备就绪！");
    qInfo() << QString("程序加载完成 [%1ms]").arg(timer.elapsed()).toUtf8().constData();

    // 启动时自动检测更新（如果开启了自动更新）
    if (mSettings->loadConfig("自动更新") == "true")
    {
        mSettings->autoCheckForUpdates();
    }

    // 更新完成后展示更新内容（"立即体验"），延迟到事件循环就绪后
    QTimer::singleShot(500, mSettings, &Settings::showUpdateCompleteDialogIfNeeded);

    // 预热：延迟到事件循环空闲后，静默创建并离屏渲染各窗口，消除首次打开卡顿
    mSettings->prewarmWindow();

#ifdef QT_DEBUG
    mSettings->showWindow();
#endif
}


LazyDogTools::~LazyDogTools()
{
    qInfo() << "程序退出";
}

void LazyDogTools::onMessageAvailable(QString message)
{
    if (message == "Only one program instance is allowed to run.")
    {
        TrayManager::instance().showMessage("LazyDogTools", "LazyDogTools 已经在运行。");
        qInfo() << "Second instance refused.";
        return;
    }
    qWarning() << "Unknown message: " << message;
}

void LazyDogTools::initTools()
{
    // 音频助手的热键列表（名称 + 说明）
    const QList<ToolHotkey> hotkeys = {
        {"切换模式", "在进程、窗口、智能模式间循环切换"},
        {"锁定设备", "锁定或解锁当前音频设备"},
        {"切换场景", "在游戏、影音、普通场景间循环切换"}
    };

    ToolManager::instance().registerTool<AudioHelper>("音频助手",
                                                {"音频助手", ":/ico/audiohelper.svg", "一款根据场景自动切换音频设备的小助手",
                                                hotkeys,
                                                true },
                                                [this]() { return new AudioHelper(this); });

    // 电量助手
    ToolManager::instance().registerTool<BatteryHelper>("电量助手",
                                                {"电量助手", ":/ico/battery.svg", "一款显示鼠标、键盘、耳机与手柄电量的小助手",
                                                {},
                                                true },
                                                [this]() { return new BatteryHelper(this); });

    // 单词助手
    const QList<ToolHotkey> wordHotkeys = {
        {"打开窗口", "打开单词助手并输入要查询的内容"},
        {"立即复习", "从单词本中取一条内容弹出复习"}
    };
    ToolManager::instance().registerTool<WordHelper>("单词助手",
                                                {"单词助手", ":/ico/wordhelper.svg", "一款由大模型讲解、不定时弹窗复习的背单词小助手",
                                                wordHotkeys,
                                                true },
                                                [this]() { return new WordHelper(this); });
}

void LazyDogTools::initTray()
{
    Settings *settings = mSettings;
    // 添加托盘菜单项
    TrayManager &trayManager = TrayManager::instance();
    trayManager.setMainAction([settings]() { settings->showWindow(); });
    trayManager.addMenuItem("首选项", [settings]() { settings->showWindow(); }, nullptr, QIcon(":/ico/settings2.svg"));
    trayManager.addSeparator();

    ToolManager& toolManager = ToolManager::instance();
    const ToolInfoMap& allToolsInfo = toolManager.getAllTools();
    for (const QString &toolId : toolManager.toolIds())
    {
        const ToolInfo &toolInfo = allToolsInfo.value(toolId);
        if (!toolInfo.enabled)
            continue;
        ToolModel *tool = toolManager.getCreatedTool(toolId);
        if (tool)
            trayManager.addMenuItem(toolInfo.Name, [tool]() { tool->showWindow(); }, nullptr, QIcon(toolInfo.IconPath));
    }

    // 添加固定项
    trayManager.addSeparator();
    trayManager.addMenuItem("检查更新", [settings]() { settings->checkForUpdates(); }, nullptr, QIcon(":/ico/loop.svg"));
    trayManager.addMenuItem("退出", []() { QApplication::exit(0); }, nullptr, QIcon(":/ico/close.svg"));
}

void LazyDogTools::trayUpdate()
{
    TrayManager::instance().clear();
    initTray();
}
