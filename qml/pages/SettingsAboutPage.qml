import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 关于页面（居中应用图标 + 信息卡片）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // 应用图标 + 名称（居中）
        Column {
            Layout.fillWidth: true
            topPadding: T.Theme.marginXLarge
            spacing: 10

            // 圆角图标（iOS 风格，带柔和阴影）
            Rectangle {
                width: 72
                height: 72
                radius: T.Theme.radiusXLarge
                color: T.Theme.bgCard
                anchors.horizontalCenter: parent.horizontalCenter

                layer.enabled: true
                layer.effect: DropShadow {
                    radius: 12
                    samples: 17
                    color: T.Theme.isDark ? "#1E000000" : "#12000000"
                    verticalOffset: 2
                }

                Image {
                    anchors.fill: parent
                    anchors.margins: 4
                    source: "qrc:/ico/favicon_64.ico"
                    fillMode: Image.PreserveAspectFit
                }
            }

            Text {
                text: "LazyDogTools"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: T.Theme.fontSizeXXLarge
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightSemibold
                color: T.Theme.textPrimary
            }

            Text {
                text: "版本 " + Settings.currentVersion + " (" + Settings.buildDate + ")"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                font.pixelSize: T.Theme.fontSizeMedium
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightRegular
                color: T.Theme.textSecondary
            }
        }

        // 信息卡片
        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            ColumnLayout {
                width: parent.width
                spacing: 0

                C.SettingsRow {
                    iconSource: "qrc:/ico/information-line.svg"
                    title: "关于"
                    C.AppButton {
                        primary: false
                        text: "查看"
                        onClicked: showRichText("关于", "qrc:/text/about.html", true)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/history-line.svg"
                    title: "更新历史"
                    C.AppButton {
                        primary: false
                        text: "查看"
                        onClicked: showRichText("更新历史", "qrc:/text/update_log.html", true)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/scales-line.svg"
                    title: "开源协议"
                    C.AppButton {
                        primary: false
                        text: "查看"
                        onClicked: showRichText("开源协议", "qrc:/text/license.txt", false)
                    }
                }
            }
        }

        // 版权信息
        Text {
            text: "版权所有 © 2024-2026 Asteri5m"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textTertiary
            Layout.alignment: Qt.AlignHCenter
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            Layout.topMargin: T.Theme.marginLarge
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }

    // 富文本展示对话框（现代化圆角卡片，适配深浅色）
    // 显示在菜单栏右边到窗口右边的区域，上下右贴边留 4px
    Dialog {
        id: richDialog
        width: scroll.availableWidth - 4
        height: scroll.height - 8
        modal: true
        title: ""
        x: 0
        y: 4

        // 入场 / 出场：从右侧滑入滑出
        enter: Transition {
            NumberAnimation {
                property: "x"
                from: richDialog.width
                to: 0
                duration: 260
                easing.type: Easing.OutCubic
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "x"
                to: richDialog.width
                duration: 220
                easing.type: Easing.InCubic
            }
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
        }

        // 标题栏：返回按钮 + 标题
        header: RowLayout {
            height: 44
            spacing: 0

            // 返回按钮（样式同标题栏最小化按钮，hover 放大微交互）
            Button {
                id: backButton
                implicitWidth: 40
                implicitHeight: 32
                Layout.leftMargin: T.Theme.marginSmall

                property real btnScale: 1.0

                onHoveredChanged: {
                    if (hovered) {
                        scaleOutAnim.stop()
                        scaleInAnim.restart()
                    } else {
                        scaleInAnim.stop()
                        scaleOutAnim.restart()
                    }
                }

                NumberAnimation {
                    id: scaleInAnim
                    target: backButton
                    property: "btnScale"
                    to: 1.1
                    duration: 90
                    easing.type: Easing.OutQuad
                }

                NumberAnimation {
                    id: scaleOutAnim
                    target: backButton
                    property: "btnScale"
                    to: 1.0
                    duration: 90
                    easing.type: Easing.OutQuad
                }

                background: Rectangle {
                    anchors.fill: parent
                    anchors.margins: 3
                    radius: 6
                    color: backButton.down
                           ? T.Theme.titlebarWashStrong
                           : backButton.hovered
                             ? T.Theme.titlebarWash
                             : "transparent"
                    Behavior on color { ColorAnimation { duration: 100 } }
                }

                contentItem: Item {
                    // 原图（隐藏，作为 ColorOverlay 源）
                    Image {
                        id: backIconImage
                        source: "qrc:/ico/back.svg"
                        width: 16
                        height: 16
                        anchors.centerIn: parent
                        sourceSize.width: 16
                        sourceSize.height: 16
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }

                    ColorOverlay {
                        anchors.fill: backIconImage
                        source: backIconImage
                        color: T.Theme.textPrimary
                    }
                }

                scale: btnScale
                transformOrigin: Item.Center

                onClicked: richDialog.close()
            }

            Text {
                text: richDialog.title
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightSemibold
                font.pixelSize: T.Theme.fontSizeLarge
                leftPadding: T.Theme.marginSmall
                rightPadding: T.Theme.marginLarge
                Layout.fillWidth: true
                verticalAlignment: Text.AlignVCenter
            }
        }

        contentItem: ScrollView {
            id: richScroll
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

            Text {
                id: richText
                width: richScroll.contentItem.width
                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                leftPadding: T.Theme.marginLarge
                rightPadding: T.Theme.marginLarge
                text: richDialog.content
                textFormat: richDialog.isHtml ? Text.RichText : Text.PlainText
                color: T.Theme.textPrimary
                linkColor: T.Theme.accent
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightRegular
                font.pixelSize: T.Theme.fontSizeMedium
                onLinkActivated: (link) => Qt.openUrlExternally(link)
            }
        }

        property string content: ""
        property bool isHtml: false
    }

    function showRichText(title, file, isHtml) {
        richDialog.title = title
        richDialog.isHtml = isHtml
        richDialog.content = Settings.readTextFile(file)
        richDialog.open()
    }
}
