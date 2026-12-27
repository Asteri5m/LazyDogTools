#include "LazyDogTools.h"
#include "utils/UAC.h"
#include "utils/Custom.h"
#include "managers/LogHandler.h"
#include "managers/SingleApplication.h"
#include "managers/Settings.h"
#include "managers/FeedbackManager.h"
#include "managers/ThemeManager.h"
#include "managers/ToolManager.h"
#include "managers/TrayManager.h"
#include "platform/AcrylicBackend.h"
#include "AudioHelper/AudioHelper.h"
#include "AudioHelper/TaskMonitor.h"
#include "AudioHelper/IconProvider.h"
#include "BatteryHelper/BatteryHelper.h"
#include "WordHelper/WordHelper.h"
#include "utils/Constants.h"
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QDir>
#include <QFile>
#include <Windows.h>

// freetype 字体引擎标记文件路径（与 ThemeManager 共享）
static QString freetypeFlagPath()
{
    QDir dir("data");
    if (!dir.exists()) dir.mkpath(".");
    return dir.filePath("freetype.flag");
}

// 决定是否启用 freetype 字体引擎：
// 首次运行（标记文件不存在）时根据系统 DPI 检测决定，之后从标记文件读取。
static bool resolveFreetypeEnabled()
{
    QString flagPath = freetypeFlagPath();

    // 已存在标记文件则直接读取
    if (QFile::exists(flagPath))
    {
        QFile file(flagPath);
        if (file.open(QIODevice::ReadOnly))
        {
            bool enabled = QString::fromUtf8(file.readAll()).trimmed() == "true";
            file.close();
            return enabled;
        }
    }

    // 首次运行：根据系统 DPI 检测（高 DPI 下启用 freetype 以获得更好的字体渲染）
    bool highDpi = false;
    typedef UINT (WINAPI *GetDpiForSystemFn)(void);
    HMODULE user32 = LoadLibraryW(L"user32.dll");
    if (user32)
    {
        GetDpiForSystemFn getDpi = (GetDpiForSystemFn)GetProcAddress(user32, "GetDpiForSystem");
        if (getDpi)
        {
            UINT dpi = getDpi();
            highDpi = dpi >= 120;   // >= 120 DPI 即 125% 缩放及以上
        }
        FreeLibrary(user32);
    }

    // 将检测结果写入标记文件，供下次启动读取
    QFile file(flagPath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(highDpi ? "true" : "false");
        file.close();
    }

    return highDpi;
}


int main(int argc, char *argv[])
{
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    // 维护模式：需在 SingleApplication / 日志 / 界面初始化之前处理，
    // 避免更新进程在 update 目录生成日志和数据，或被单例检查拦截
    bool isStartup = false;
    bool isUpdate = false;
    bool isClear = false;
    for (int i = 1; i < argc; ++i)
    {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == "-startup") isStartup = true;
        else if (arg == "-update") isUpdate = true;
        else if (arg == "-clear") isClear = true;
    }

    if (isStartup || isUpdate || isClear)
    {
        QCoreApplication core(argc, argv);
        if (isStartup)
            return UAC::setApplicationStartup(true, true) ? 0 : 1;
        if (isUpdate)
            return Settings::updateApp() ? 0 : 1;

        // -clear：先等待更新进程退出，清理 update 目录与临时文件，再启动主程序
        Sleep(1500);
        Settings::clearUpdate();
        const QString appPath = QCoreApplication::applicationFilePath();
        if (!QProcess::startDetached(appPath, QStringList(),
                                     QCoreApplication::applicationDirPath()))
        {
            qWarning() << "重新启动程序失败:" << appPath;
        }
        return 0;
    }

    // freetype 字体引擎：首次运行检测决定，之后从数据库读取（重启后生效）
    const bool freetypeEnabled = resolveFreetypeEnabled();
    if (freetypeEnabled)
        qputenv("QT_QPA_PLATFORM", "windows:fontengine=freetype");

    try {
        // 设置全局日志，初始为debug，直到加载到设置内容后修改
        qInstallMessageHandler(LogHandler::messageHandler);
        // 设置全局未处理异常过滤器
        SetUnhandledExceptionFilter(LogHandler::UnhandledExceptionFilter);

        SingleApplication a(argc, argv, "LazyDogTools-SingleApplication");

#ifdef QT_NO_DEBUG
        if (a.isRunning())
        {
            a.sendMessage("Only one program instance is allowed to run.");
            return 0;
        }
#endif

        { // 限制作用域
            Settings s;
            // 检查是否需要管理员权限启动（调试版跳过：提权后的新进程没有 Qt Creator 提供的 Qt 路径，会因缺少 DLL 无法启动）
#ifndef QT_DEBUG
            if (s.loadConfig("管理员模式启动") == "true" && !UAC::isRunAsAdmin())
            {
                if (UAC::runAsAdmin())
                {
                    return 0; // 当前普通权限的程序实例退出
                }
                else
                    qWarning() << "管理员权限启动失败，将以普通权限继续运行";
            }
#endif
            s.deleteLater();
        }

        if (UAC::isRunAsAdmin())
        {
            qInfo() << "正在以管理员权限启动程序";
        }

        // 设置字体
        QFont font;
        font.setFamilies({FONT_FAMILY_PRIMARY, FONT_FAMILY_DEFAULT});
        a.setFont(font);

        LazyDogTools w;
        QObject::connect(&a, SIGNAL(signalMessageAvailable(QString)), &w, SLOT(onMessageAvailable(QString)));
        QApplication::setQuitOnLastWindowClosed(false);

        // 初始化主题管理器（信号会在首次加载设置时触发）
        ThemeManager &themeManager = ThemeManager::instance();
        Q_UNUSED(themeManager);

        // ============ 注册 QML 单例 ============
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "ThemeManager", &ThemeManager::instance());
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "AcrylicBackend", &AcrylicBackend::instance());
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "ToolManager", &ToolManager::instance());
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "TrayManager", &TrayManager::instance());

        // Settings 由 LazyDogTools 持有，通过 context 暴露
        Settings *settings = w.settings();
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "Settings", settings);

        // AudioHelper 作为 QML 单例，无论工具是否启用都强制创建并注册
        const QString audioToolId = "音频助手";
        AudioHelper *audioHelper = qobject_cast<AudioHelper*>(ToolManager::instance().ensureCreated(audioToolId));
        if (audioHelper)
        {
            qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "AudioHelper", audioHelper);
        }
        else
        {
            qWarning() << "AudioHelper 创建失败，无法注册 QML 单例";
        }

        // BatteryHelper：电量助手作为 QML 单例强制创建并注册
        const QString batteryToolId = "电量助手";
        BatteryHelper *batteryHelper = qobject_cast<BatteryHelper*>(ToolManager::instance().ensureCreated(batteryToolId));
        if (batteryHelper)
        {
            qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "BatteryHelper", batteryHelper);
        }
        else
        {
            qWarning() << "BatteryHelper 创建失败，无法注册 QML 单例";
        }

        // WordHelper：单词助手作为 QML 单例强制创建并注册
        const QString wordToolId = "单词助手";
        WordHelper *wordHelper = qobject_cast<WordHelper*>(ToolManager::instance().ensureCreated(wordToolId));
        if (wordHelper)
        {
            qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "WordHelper", wordHelper);
        }
        else
        {
            qWarning() << "WordHelper 创建失败，无法注册 QML 单例";
        }

        // FeedbackManager：用户反馈的签名请求与本地记录
        static FeedbackManager feedbackManager;
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "Feedback", &feedbackManager);

        // TaskMonitor：暴露进程/窗口枚举给 QML（添加关联项时使用）
        static TaskMonitor taskMonitor;
        taskMonitor.update();
        qmlRegisterSingletonInstance("LazyDogTools", 1, 0, "TaskMonitor", &taskMonitor);

        // 强制使用 Basic 风格，使自定义控件样式（background/contentItem/indicator）生效
        QQuickStyle::setStyle("Basic");

        // 启用 freetype 时让 Qt Quick 文本也使用原生字体栅格化（freetype 引擎），
        // 避免默认距离场渲染使窗口文字不受 freetype 引擎影响
        if (freetypeEnabled)
            QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);

        // 注册 Theme 单例（QML 文件作为单例类型）
        qmlRegisterSingletonType(QUrl("qrc:/qml/Theme.qml"), "LazyDogTools.Theme", 1, 0, "Theme");

        // 创建 QML 引擎并加载主界面
        QQmlApplicationEngine engine;
        // 注册文件/文件夹图标提供者（image://icon/<path>）
        engine.addImageProvider(QStringLiteral("icon"), new IconProvider());
        engine.load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
        if (engine.rootObjects().isEmpty())
        {
            qCritical() << "QML 主界面加载失败";
            return 1;
        }

        return a.exec();
    }
    catch (const std::exception& e) {
        qCritical() << "捕获到异常:" << e.what();
        qCritical() << "堆栈信息:\n" << getStackTrace();
        
        // 重新启动应用程序
        QProcess::startDetached(QCoreApplication::applicationFilePath());
        return 1;
    }
    catch (...) {
        qCritical() << "捕获到未知异常";
        qCritical() << "堆栈信息:\n" << getStackTrace();
        
        // 重新启动应用程序
        QProcess::startDetached(QCoreApplication::applicationFilePath());
        return 1;
    }
}
