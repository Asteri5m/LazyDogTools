QT       += core gui svg sql network qml quick quickcontrols2

greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

CONFIG += c++17

LIBS += -lUser32 -lGdi32 -lDbgHelp -lversion -lole32 -lsetupapi -lhid -lcfgmgr32 -lcrypt32 -lshell32 -loleaut32

# You can make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0

SOURCES += \
    main.cpp \
    LazyDogTools.cpp

SOURCES += \
    managers/SingleApplication.cpp \
    managers/HotkeyManager.cpp \
    managers/FeedbackManager.cpp \
    managers/LogHandler.cpp \
    managers/Settings.cpp \
    managers/ThemeManager.cpp \
    managers/ToolManager.cpp \
    managers/TrayManager.cpp

SOURCES += \
    models/ToolModel.cpp

SOURCES += \
    platform/AcrylicBackend.cpp

SOURCES += \
    AudioHelper/AudioDatabase.cpp \
    AudioHelper/AudioHelper.cpp \
    AudioHelper/AudioHelperServer.cpp \
    AudioHelper/AudioManager.cpp \
    AudioHelper/TaskMonitor.cpp

SOURCES += \
    BatteryHelper/BatteryHelper.cpp \
    BatteryHelper/BatteryMonitor.cpp \
    BatteryHelper/BatteryProtocols.cpp \
    BatteryHelper/BatteryProtocolData.cpp

SOURCES += \
    WordHelper/SelectionWatcher.cpp \
    WordHelper/WordHelper.cpp \
    WordHelper/WordLlmClient.cpp \
    WordHelper/WordSpeech.cpp \
    WordHelper/WordStore.cpp

HEADERS += \
    LazyDogTools.h

HEADERS += \
    utils/Constants.h \
    utils/Custom.h \
    utils/UAC.h

HEADERS += \
    managers/SingleApplication.h \
    managers/HotkeyManager.h \
    managers/FeedbackManager.h \
    managers/LogHandler.h \
    managers/Settings.h \
    managers/ThemeManager.h \
    managers/ToolManager.h \
    managers/TrayManager.h

HEADERS += \
    models/ToolModel.h

HEADERS += \
    platform/AcrylicBackend.h

HEADERS += \
    AudioHelper/AudioCustom.h \
    AudioHelper/AudioDatabase.h \
    AudioHelper/AudioHelper.h \
    AudioHelper/AudioHelperServer.h \
    AudioHelper/AudioManager.h \
    AudioHelper/PolicyConfig.h \
    AudioHelper/TaskMonitor.h \
    AudioHelper/IconProvider.h

HEADERS += \
    BatteryHelper/BatteryHelper.h \
    BatteryHelper/BatteryMonitor.h \
    BatteryHelper/BatteryProtocols.h

HEADERS += \
    WordHelper/SelectionWatcher.h \
    WordHelper/WordHelper.h \
    WordHelper/WordLlmClient.h \
    WordHelper/WordSpeech.h \
    WordHelper/WordStore.h

#设置图标
RC_ICONS = images\ico\favicon.ico

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target


RESOURCES += \
    images.qrc \
    text.qrc \
    qml.qrc

QML_IMPORT_PATH =

QMAKE_PROJECT_DEPTH = 0

# 关闭 nmake 批量推导规则：源码路径含空格时该规则无法匹配，会报 LNK1181 找不到 main.obj
win32-msvc*: CONFIG += no_batch

DEFINES += QT_MESSAGELOGCONTEXT

# 版本信息
VERSION = 0.2.1
# 语言
RC_LANG = 0x0004
# 产品名称
QMAKE_TARGET_PRODUCT = LazyDogTools
# 详细描述
QMAKE_TARGET_DESCRIPTION = LazyDogTools
# 版权
QMAKE_TARGET_COPYRIGHT = Copyright(C) 2024
