import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "pages" as P
import "components" as C

// 首选项窗口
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

                P.SettingsAppPage {}
                C.LazyPage { sourceComponent: P.SettingsBasePage {} }
                C.LazyPage { sourceComponent: P.SettingsThemePage {} }
                C.LazyPage { sourceComponent: P.SettingsHotkeyPage {} }
                C.LazyPage {
                    id: aboutPage
                    sourceComponent: P.SettingsAboutPage {}
                }
            }
        }
    }

    // 有未提交的反馈或未处理的更新提示时，关闭窗口后保留内容
    readonly property bool keepAlive: (aboutPage.item !== null && aboutPage.item.hasUnsavedWork)
                                      || updateDialog.visible

    Component.onCompleted: AcrylicBackend.attach(root)

    function showUpdate(title, version, changelog, actionText, allowLater) {
        updateDialog.showUpdate(title, version, changelog, actionText, allowLater)
    }

    function showUpdateComplete(version, changelog) {
        updateDialog.showComplete(version, changelog)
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
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 20
                spacing: 6

                Text {
                    Layout.alignment: Qt.AlignVCenter
                    text: updateDialog.dialogTitle
                    color: T.Theme.textPrimary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.weight: T.Theme.fontWeightSemibold
                    renderType: Text.QtRendering
                }

                Text {
                    visible: updateDialog.version !== ""
                    Layout.alignment: Qt.AlignVCenter
                    text: "v" + updateDialog.version
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.weight: T.Theme.fontWeightMedium
                    renderType: Text.QtRendering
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

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }

                    C.AppButton {
                        visible: updateDialog.allowLater && !updateDialog.completeMode
                        text: Settings.updateState === 2 ? "后台下载" : "稍后"
                        onClicked: updateDialog.close()
                    }

                    // 下载中：按钮仅显示百分比进度
                    Rectangle {
                        visible: Settings.updateState === 2
                        Layout.preferredWidth: 88
                        Layout.preferredHeight: 28
                        radius: height / 2
                        color: T.Theme.accent

                        Text {
                            anchors.centerIn: parent
                            text: {
                                var p = Math.max(0, Math.min(1, Settings.updateProgress)) * 100
                                return p >= 100 ? "" : p.toFixed(2) + "%"
                            }
                            color: T.Theme.textOnAccent
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            font.weight: T.Theme.fontWeightMedium
                            renderType: Text.QtRendering
                        }
                    }

                    C.AppButton {
                        visible: Settings.updateState !== 2
                        Layout.preferredWidth: 88
                        primary: true
                        text: updateDialog.actionText !== "" ? updateDialog.actionText : "确定"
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
