import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "components" as C

// 单词助手划词翻译：先在选中文字旁显示“查询”按钮，点击后原地变为译文卡片
// 不抢占焦点，否则原程序中的选中内容会失效
Window {
    id: root

    readonly property var quick: WordHelper.quick
    readonly property string mode: quick.state || "hidden"
    readonly property bool isButton: mode === "button"

    visible: mode !== "hidden"
    color: "transparent"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    transientParent: null
    width: isButton ? 60 : 360
    height: isButton ? 30 : content.implicitHeight + 28

    // 位于选中位置右下方，放不下时收回到屏幕内
    function applyPosition() {
        if (mode === "hidden")
            return
        var area = WordHelper.popupAreaAt(quick.x, quick.y)
        x = Math.max(area.x, Math.min(quick.x + 10, area.x + area.width - width))
        y = Math.max(area.y, Math.min(quick.y + 14, area.y + area.height - height))
    }

    Component.onCompleted: applyPosition()
    onQuickChanged: applyPosition()
    onWidthChanged: applyPosition()
    onHeightChanged: applyPosition()

    // 不需要查询时按钮自动消失
    Timer {
        interval: 5000
        running: root.isButton && !buttonHover.hovered
        onTriggered: WordHelper.quickClose()
    }

    component Label: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: T.Theme.textPrimary
        font.family: T.Theme.fontPrimary
        font.pixelSize: T.Theme.fontSizeMedium
        renderType: Text.QtRendering
    }

    C.AppButton {
        anchors.fill: parent
        visible: root.isButton
        primary: true
        text: "查询"
        onClicked: WordHelper.quickQuery()
        HoverHandler { id: buttonHover }
    }

    Rectangle {
        anchors.fill: parent
        visible: !root.isButton
        radius: T.Theme.radiusLarge
        color: T.Theme.bgCard
        border.width: 1
        border.color: T.Theme.separator

        ColumnLayout {
            id: content
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 6

            // 原文（单词显示原形）
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Label {
                    text: root.quick.title || (root.quick.source || "").replace(/\s+/g, " ") || "划词翻译"
                    color: root.quick.title ? T.Theme.textPrimary : T.Theme.textSecondary
                    font.pixelSize: root.quick.title ? T.Theme.fontSizeXLarge : T.Theme.fontSizeSmall
                    font.weight: root.quick.title ? T.Theme.fontWeightSemibold : T.Theme.fontWeightRegular
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                C.IconButton {
                    Layout.alignment: Qt.AlignTop
                    visible: !!root.quick.title
                    implicitWidth: 26
                    implicitHeight: 26
                    iconSource: "qrc:/ico/speaker.svg"
                    iconColor: T.Theme.accent
                    onClicked: WordHelper.speak(root.quick.title)
                }
                C.IconButton {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 26
                    implicitHeight: 26
                    iconSize: 12
                    iconSource: "qrc:/ico/close.svg"
                    iconColor: T.Theme.textSecondary
                    onClicked: WordHelper.quickClose()
                }
            }

            Label {
                visible: text !== ""
                text: root.quick.phonetic || ""
                // 默认字体的重音符号会叠到字母上，音标固定使用系统字体
                font.family: "Segoe UI"
                font.pixelSize: T.Theme.fontSizeSmall
                color: T.Theme.textSecondary
            }

            // 译文过长时在卡片内滚动
            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(320, resultText.implicitHeight)
                contentHeight: resultText.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                Label {
                    id: resultText
                    width: parent.width - 8
                    text: root.mode === "busy" ? "正在翻译…" : (root.quick.result || "")
                    color: root.mode === "error" ? T.Theme.danger
                         : root.mode === "busy" ? T.Theme.textSecondary : T.Theme.textPrimary
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: root.mode === "done"
                spacing: 8
                C.AppButton {
                    text: copiedTimer.running ? "已复制" : "复制"
                    onClicked: {
                        WordHelper.quickCopy()
                        copiedTimer.restart()
                    }
                    Timer { id: copiedTimer; interval: 1500 }
                }
                Item { Layout.fillWidth: true }
                C.AppButton {
                    // 学习页单次最多讲解 500 个字符
                    visible: (root.quick.source || "").length <= 500
                    text: "展开学习"
                    onClicked: WordHelper.quickExpand()
                }
            }
        }
    }
}
