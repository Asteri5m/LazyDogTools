import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "pages" as P
import "components" as C

// 程序根对象：ApplicationWindow 作为主窗口（首选项），音频助手为独立窗口
ApplicationWindow {
    id: root

    // 首选项窗口属性（不可调节大小）
    title: "首选项"
    width: 680
    height: 520   // 内容 488 + 标题栏 32
    minimumWidth: 680
    minimumHeight: 520
    maximumWidth: 680
    maximumHeight: 520
    visible: false   // 先创建原生窗口并配置好材质属性，再显示，避免初始闪烁
    color: T.Theme.windowColor
    // 不使用 Qt.FramelessWindowHint：窗口必须以标准框架样式创建（无 WS_POPUP），
    // DWM 系统背景材质才生效；系统边框由 AcrylicBackend 的 WM_NCCALCSIZE 裁掉
    flags: Qt.Window
    background: Rectangle { color: "transparent" }

    // 重新显示时恢复圆角（窗口隐藏后 DWM 圆角可能丢失）
    onVisibleChanged: {
        if (visible)
            AcrylicBackend.setRoundedCorners(root, true)
    }

    // 自绘标题栏 + 内容
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 自绘标题栏
        C.TitleBar {
            Layout.fillWidth: true
            windowTitle: "首选项"
            windowIcon: "qrc:/ico/favicon_64.ico"
            resizable: false   // 不可调节大小，隐藏最大化按钮
            onMinimizeRequested: root.showMinimized()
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
                    { icon: "qrc:/ico/apps.svg", name: "应用" },
                    { icon: "qrc:/ico/settings.svg", name: "基础" },
                    { icon: "qrc:/ico/palette.svg", name: "外观" },
                    { icon: "qrc:/ico/keyboard.svg", name: "热键" },
                    { icon: "qrc:/ico/at.svg", name: "关于" }
                ]
                onActivate: (index) => contentStack.currentIndex = index
            }

            // 右侧内容区
            StackLayout {
                id: contentStack
                Layout.fillWidth: true
                Layout.fillHeight: true

                P.SettingsAppPage {}
                P.SettingsBasePage {}
                P.SettingsThemePage {}
                P.SettingsHotkeyPage {}
                P.SettingsAboutPage {}
            }
        }
    }

    // 音频助手窗口
    AudioHelperWindow {
        id: audioHelperWindow
    }

    // 电量助手窗口
    BatteryHelperWindow {
        id: batteryHelperWindow
    }

    // 电量助手悬浮窗
    BatteryFloatWindow {
        id: batteryFloatWindow
        anchorWindow: batteryHelperWindow
    }

    Component.onCompleted: {
        // 默认隐藏启动，仅显示托盘图标；需要时通过托盘菜单或更新提示再显示窗口
        updateAcrylic()
        AcrylicBackend.attach(root)
    }

    // 显示首选项主窗口（窗口关闭后原生窗口可能已销毁，需先以隐藏状态重建并配置材质）
    function showMainWindow() {
        AcrylicBackend.prepareWindow(root)
        root.show()
        root.requestActivate()
    }

    function updateAcrylic() {
        AcrylicBackend.backdropType = T.Theme.backgroundTexture
        AcrylicBackend.darkMode = T.Theme.isDark
        AcrylicBackend.opacity = T.Theme.acrylicOpacity
    }

    // 主题变化时刷新背景材质
    Connections {
        target: ThemeManager
        function onThemeChanged() { root.updateAcrylic() }
        function onBackgroundTextureChanged() { root.updateAcrylic() }
        function onIsDarkModeChanged() { root.updateAcrylic() }
        function onAcrylicEnabledChanged() { root.updateAcrylic() }
        function onAcrylicOpacityChanged() { root.updateAcrylic() }
    }

    // 首选项展示请求（托盘点击）
    Connections {
        target: Settings
        function onShowWindowRequested() {
            root.showMainWindow()
        }
        function onUpdateDialogRequested(title, version, changelog, actionText, allowLater) {
            // 手动从托盘“检查更新”检测到新版本时窗口可能处于隐藏状态，先展示窗口再弹窗
            if (!root.visible)
                root.showMainWindow()
            updateDialog.showUpdate(title, version, changelog, actionText, allowLater)
        }
        function onUpdateCompleteRequested(version, changelog) {
            // 更新完成后的“立即体验”提示需要窗口可见
            if (!root.visible)
                root.showMainWindow()
            updateDialog.showComplete(version, changelog)
        }
    }

    // 音频助手展示请求
    Connections {
        target: AudioHelper
        function onShowWindowRequested() {
            AcrylicBackend.prepareWindow(audioHelperWindow)
            audioHelperWindow.visible = true
            audioHelperWindow.requestActivate()
        }
        function onHideWindowRequested() {
            // 工具被停用时关闭已打开的音频助手窗口
            if (audioHelperWindow.visible)
                audioHelperWindow.close()
        }
    }

    // 电量助手展示请求
    Connections {
        target: BatteryHelper
        function onShowWindowRequested() {
            AcrylicBackend.prepareWindow(batteryHelperWindow)
            batteryHelperWindow.visible = true
            batteryHelperWindow.requestActivate()
        }
        function onHideWindowRequested() {
            // 工具被停用时关闭已打开的电量助手窗口
            if (batteryHelperWindow.visible)
                batteryHelperWindow.close()
        }
    }

    // 更新提示弹窗（发现新版本 / 更新就绪 / 更新完成）
    Dialog {
        id: updateDialog
        parent: Overlay.overlay
        width: 440
        height: 340
        modal: true
        focus: true
        padding: 0
        closePolicy: updateDialog.allowLater
                     ? (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
                     : Popup.NoAutoClose

        property bool completeMode: false
        property bool allowLater: true
        property string dialogTitle: "更新"
        property string version: ""
        property string changelog: ""
        property string actionText: ""

        function showUpdate(title, ver, log, action, canLater) {
            completeMode = false
            dialogTitle = title
            version = ver || ""
            changelog = log || ""
            actionText = action
            allowLater = canLater
            open()
        }

        function showComplete(ver, log) {
            completeMode = true
            dialogTitle = "更新完成"
            version = ver || ""
            changelog = log || ""
            actionText = "立即体验"
            allowLater = false
            open()
        }

        function formatSize(bytes) {
            if (!bytes || bytes <= 0)
                return "0 B"
            if (bytes < 1024)
                return bytes + " B"
            if (bytes < 1024 * 1024)
                return (bytes / 1024).toFixed(1) + " KB"
            return (bytes / (1024 * 1024)).toFixed(1) + " MB"
        }

        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0

        Overlay.modal: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        header: Item {
            implicitHeight: 48

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 8

                Text {
                    text: updateDialog.dialogTitle
                    color: T.Theme.textPrimary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.weight: T.Theme.fontWeightSemibold
                    renderType: Text.QtRendering
                }

                Text {
                    visible: updateDialog.version !== ""
                    text: "v" + updateDialog.version
                    color: T.Theme.accent
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.weight: T.Theme.fontWeightMedium
                    renderType: Text.QtRendering
                    Layout.alignment: Qt.AlignBaseline
                }
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.bottomMargin: 16
                spacing: 12

                ScrollView {
                    id: updateLogScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    Text {
                        width: updateLogScroll.availableWidth
                        text: updateDialog.changelog.length > 0
                              ? updateDialog.changelog
                              : "暂无更新说明。"
                        textFormat: Text.MarkdownText
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        color: T.Theme.textSecondary
                        linkColor: T.Theme.accent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                        onLinkActivated: (link) => Qt.openUrlExternally(link)
                    }
                }

                // 下载进度（下载中显示，不提供取消）
                ColumnLayout {
                    visible: Settings.updateState === 2
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        Layout.fillWidth: true
                        text: "正在下载 " + Math.round(Settings.updateProgress * 100) + "%"
                              + (Settings.updateTotalSize > 0
                                 ? " · " + updateDialog.formatSize(Settings.updateDownloaded)
                                   + " / " + updateDialog.formatSize(Settings.updateTotalSize)
                                 : "")
                              + (Settings.updateSourceName !== ""
                                 ? " · 来源：" + Settings.updateSourceName : "")
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 4
                        radius: 2
                        color: T.Theme.fillTertiary

                        Rectangle {
                            height: parent.height
                            width: Math.max(0, Math.min(1, Settings.updateProgress)) * parent.width
                            radius: 2
                            color: T.Theme.accent
                            Behavior on width {
                                NumberAnimation { duration: 100; easing.type: Easing.OutQuad }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }

                    C.AppButton {
                        visible: updateDialog.allowLater && !updateDialog.completeMode
                        text: "稍后"
                        onClicked: updateDialog.close()
                    }

                    C.AppButton {
                        primary: true
                        text: Settings.updateState === 2
                              ? "下载中"
                              : (updateDialog.actionText !== "" ? updateDialog.actionText : "确定")
                        enabled: Settings.updateState !== 2
                        onClicked: {
                            const action = updateDialog.actionText
                            const isComplete = updateDialog.completeMode
                            // 点击下载后保持弹窗打开并显示下载进度，就绪后原地切换为“立即安装”
                            if (action === "立即下载") {
                                Settings.downloadLatestUpdate()
                                return
                            }
                            updateDialog.close()
                            if (isComplete)
                                return
                            if (action === "立即安装" || action === "立即重启")
                                Settings.doInstallUpdate()
                        }
                    }
                }
            }
        }
    }
}
