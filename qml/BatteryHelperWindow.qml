import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "pages" as P
import "components" as C

// 电量助手窗口（侧边栏导航）
Window {
    id: root

    title: "电量助手"
    width: 760
    height: 560   // 528 + 标题栏 32
    minimumWidth: 760
    minimumHeight: 560
    visible: false
    color: T.Theme.windowColor
    // 不使用 Qt.FramelessWindowHint：系统背景材质要求标准框架样式窗口，
    // 系统边框由 AcrylicBackend 的 WM_NCCALCSIZE 裁掉
    flags: Qt.Window
    // 独立顶层窗口：断开与首选项窗口的 transient parent 关系
    transientParent: null

    property bool framelessMaximized: false
    // 设备设置对话框未处理完时，关闭窗口后保留内容
    readonly property bool keepAlive: devicePage.modalActive

    onClosing: {
        visible = false
    }

    // 自定义最大化：铺满当前屏幕工作区，避免标准框架窗口最大化时
    // 系统按不可见边框外扩导致标题栏偏上、左右和底部超出屏幕
    function toggleFramelessMaximized() {
        framelessMaximized = AcrylicBackend.toggleMaximized(root)
    }

    onVisibilityChanged: {
        // 通过系统快捷方式/拖拽贴靠触发的原生最大化也转换为自定义最大化
        if (root.visibility === Window.Maximized) {
            Qt.callLater(function() {
                if (root.visibility === Window.Maximized) {
                    root.showNormal()
                    root.framelessMaximized = false
                    root.toggleFramelessMaximized()
                }
            })
        }
    }

    // 重新显示时恢复圆角（窗口隐藏后 DWM 圆角可能丢失）
    onVisibleChanged: {
        if (visible && !framelessMaximized)
            AcrylicBackend.setRoundedCorners(root, true)
    }

    // 系统贴靠等外部操作已退出自定义最大化时，同步按钮/状态
    Connections {
        target: AcrylicBackend
        function onWindowMaximizedChanged(window, maximized) {
            if (window === root)
                root.framelessMaximized = maximized
        }
    }

    Component.onCompleted: {
        AcrylicBackend.attach(root)
        // 启用原生边缘缩放与 Windows 拖拽贴靠行为
        AcrylicBackend.enableFramelessResize(root)
    }

    // 自绘标题栏 + 内容
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 自绘标题栏
        C.TitleBar {
            Layout.fillWidth: true
            windowTitle: "电量助手"
            windowIcon: "qrc:/ico/battery.svg"
            resizable: true
            maximized: root.framelessMaximized
            restoreOnDrag: true
            onDragRestoreRequested: (localX, localY) => {
                root.framelessMaximized = AcrylicBackend.restoreMaximizedForDrag(root, localX, localY)
            }
            onMinimizeRequested: root.showMinimized()
            onMaximizeRequested: root.toggleFramelessMaximized()
            onCloseRequested: root.close()
        }

        // 导航 + 内容
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // 左侧导航栏
            C.Sidebar {
                Layout.preferredWidth: T.Theme.sidebarWidth
                Layout.fillHeight: true
                currentIndex: contentStack.currentIndex
                model: [
                    { icon: "qrc:/ico/device-list.svg", name: "设备列表" },
                    { icon: "qrc:/ico/adapted-devices.svg", name: "适配清单" },
                    { icon: "qrc:/ico/user-settings.svg", name: "偏好" }
                ]
                onActivate: (index) => contentStack.currentIndex = index
                onPreloadRequested: (index) => {
                    // 首页随窗口创建，不是按需页面
                    if (index > 0)
                        contentStack.itemAt(index).preload()
                }
            }

            // 右侧内容区
            StackLayout {
                id: contentStack
                Layout.fillWidth: true
                Layout.fillHeight: true

                P.BatteryHelperDevicePage {
                    id: devicePage
                }
                C.LazyPage { sourceComponent: P.BatteryHelperSupportedPage {} }
                C.LazyPage { sourceComponent: P.BatteryHelperPrefsPage {} }
            }
        }
    }

    // 设备对话框模态遮罩：覆盖整个窗口，点击时触发对话框抖动提示
    Rectangle {
        anchors.fill: parent
        visible: devicePage.modalActive
        z: 1000
        color: T.Theme.isDark ? "#80000000" : "#33000000"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: devicePage.showModalHint()
        }
    }
}
