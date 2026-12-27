import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "components" as C

// 单词助手复习弹窗：在屏幕角落显示一条内容，不抢占键盘焦点
Window {
    id: root

    property var item: ({})
    property bool revealed: false
    property bool answered: false
    property int remainingMs: 0
    property int totalMs: 0
    // “自定义”位置时可以用鼠标拖动
    property bool draggable: false
    readonly property var example: item.examples && item.examples.length > 0 ? item.examples[0] : null

    visible: false
    color: "transparent"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    transientParent: null
    width: 340
    height: content.implicitHeight + 32

    function present(newItem) {
        item = newItem
        revealed = false
        answered = false
        var seconds = parseInt(WordHelper.queryConfig("停留时间"))
        totalMs = isNaN(seconds) ? 0 : seconds * 1000
        remainingMs = totalMs
        applyPosition()
        visible = true
        Qt.callLater(applyPosition)
    }

    function applyPosition() {
        if (dragArea.pressed)
            return
        var area = WordHelper.popupArea()
        var position = WordHelper.queryConfig("弹窗位置")
        var margin = 16
        draggable = position === "自定义"
        var savedX = WordHelper.queryConfig("弹窗X")
        var savedY = WordHelper.queryConfig("弹窗Y")
        if (draggable && savedX !== "" && savedY !== "") {
            // 屏幕布局或弹窗高度变化后，保证弹窗仍完整可见
            var customX = Number(savedX)
            var customY = Number(savedY)
            area = WordHelper.popupAreaAt(customX + width / 2, customY + 20)
            x = Math.max(area.x, Math.min(customX, area.x + area.width - width))
            y = Math.max(area.y, Math.min(customY, area.y + area.height - height))
            return
        }
        // 自定义位置在拖动之前与“右下”相同
        x = position.indexOf("左") >= 0 ? area.x + margin : area.x + area.width - width - margin
        y = position.indexOf("上") >= 0 ? area.y + margin : area.y + area.height - height - margin
    }

    function answer(grade) {
        if (answered)
            return
        answered = true
        WordHelper.submitReview(item.id, grade)
        if (grade === "know") {
            visible = false
            return
        }
        // 没记住时展示释义，多停留一会儿再关闭
        revealed = true
        totalMs = 8000
        remainingMs = totalMs
    }

    onHeightChanged: if (visible) applyPosition()

    Connections {
        target: WordHelper
        function onReviewRequested(newItem) { root.present(newItem) }
        function onActiveChanged() {
            if (!WordHelper.active)
                root.visible = false
        }
        function onConfigChanged(key, value) {
            if (root.visible && (key === "弹窗位置" || key === "弹窗Y"))
                Qt.callLater(root.applyPosition)
        }
    }

    Timer {
        interval: 100
        repeat: true
        running: root.visible && root.totalMs > 0 && !hover.hovered && !dragArea.pressed
        onTriggered: {
            root.remainingMs -= interval
            if (root.remainingMs <= 0)
                root.visible = false
        }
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

    component LinkText: Label {
        id: link
        signal clicked()
        Layout.fillWidth: false
        color: linkArea.containsMouse ? T.Theme.accent : T.Theme.textSecondary
        font.pixelSize: T.Theme.fontSizeSmall
        MouseArea {
            id: linkArea
            anchors.fill: parent
            anchors.margins: -4
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: link.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: T.Theme.radiusLarge
        color: T.Theme.bgCard
        border.width: 1
        border.color: T.Theme.separator
        clip: true

        HoverHandler { id: hover }

        // 拖动弹窗：位于按钮下层，以窗口内相对坐标的增量移动窗口
        MouseArea {
            id: dragArea
            anchors.fill: parent
            enabled: root.draggable
            cursorShape: !root.draggable ? Qt.ArrowCursor
                         : pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property real startX: 0
            property real startY: 0
            property bool moved: false

            onPressed: (mouse) => {
                startX = mouse.x
                startY = mouse.y
                moved = false
            }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                var dx = mouse.x - startX
                var dy = mouse.y - startY
                // 忽略点击时的轻微抖动
                if (!moved && Math.abs(dx) + Math.abs(dy) < 4)
                    return
                moved = true
                root.x += dx
                root.y += dy
            }
            onReleased: {
                if (!moved)
                    return
                WordHelper.setConfig("弹窗X", Math.round(root.x))
                WordHelper.setConfig("弹窗Y", Math.round(root.y))
                Qt.callLater(root.applyPosition)
            }
        }

        // 剩余停留时间
        Rectangle {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.leftMargin: T.Theme.radiusLarge
            anchors.bottomMargin: 1
            height: 2
            radius: 1
            visible: root.totalMs > 0
            width: (parent.width - 2 * T.Theme.radiusLarge)
                   * (root.totalMs > 0 ? Math.max(0, root.remainingMs / root.totalMs) : 0)
            color: T.Theme.accent
            opacity: 0.6
        }

        ColumnLayout {
            id: content
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Label {
                    text: root.item.text || ""
                    font.pixelSize: root.item.kind === "word" ? T.Theme.fontSizeXLarge : T.Theme.fontSizeLarge
                    font.weight: T.Theme.fontWeightSemibold
                    maximumLineCount: 5
                    elide: Text.ElideRight
                }
                C.IconButton {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 26
                    implicitHeight: 26
                    iconSource: "qrc:/ico/speaker.svg"
                    iconColor: T.Theme.accent
                    onClicked: WordHelper.speak(root.item.text || "")
                }
                C.IconButton {
                    Layout.alignment: Qt.AlignTop
                    implicitWidth: 26
                    implicitHeight: 26
                    iconSize: 12
                    iconSource: "qrc:/ico/close.svg"
                    iconColor: T.Theme.textSecondary
                    onClicked: root.visible = false
                }
            }

            Label {
                visible: text !== ""
                text: root.item.phonetic || ""
                // 默认字体的重音符号会叠到字母上，音标固定使用系统字体
                font.family: "Segoe UI"
                color: T.Theme.textSecondary
                font.pixelSize: T.Theme.fontSizeSmall
            }

            Label {
                visible: root.example !== null
                Layout.topMargin: 4
                text: root.example ? (root.example.en || "") : ""
            }

            // 释义默认隐藏，先回忆再查看
            LinkText {
                visible: !root.revealed
                Layout.topMargin: 2
                text: "点击查看释义"
                onClicked: root.revealed = true
            }
            Label {
                visible: root.revealed && root.example !== null
                text: root.example ? (root.example.zh || "") : ""
                color: T.Theme.textSecondary
            }
            Label {
                visible: root.revealed
                text: root.item.summary || ""
                color: T.Theme.accent
                font.weight: T.Theme.fontWeightMedium
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: !root.answered
                spacing: 8
                Repeater {
                    model: [
                        { label: "不认识", grade: "forget" },
                        { label: "模糊", grade: "fuzzy" },
                        { label: "认识", grade: "know" }
                    ]
                    delegate: C.AppButton {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        primary: modelData.grade === "know"
                        text: modelData.label
                        onClicked: root.answer(modelData.grade)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                LinkText {
                    text: "今天不再弹出"
                    onClicked: {
                        WordHelper.setPausedToday(true)
                        root.visible = false
                    }
                }
                Item { Layout.fillWidth: true }
                LinkText {
                    text: "展开学习"
                    color: T.Theme.accent
                    onClicked: {
                        root.visible = false
                        WordHelper.studyFromPopup(root.item.id)
                    }
                }
            }
        }
    }
}
