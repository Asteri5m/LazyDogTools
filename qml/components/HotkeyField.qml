import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 快捷键输入框：捕获按键组合
// - 点击进入输入，点击其他区域退出输入
// - Backspace/Delete 删除当前按键
// - 输入单键（非功能键）自动补全 Ctrl+Alt
Rectangle {
    id: root

    property string hotkeyKey: ""
    property string sequence: ""
    property bool alert: false
    property string alertText: ""      // 冲突提示文本
    signal sequenceCommitted()
    signal cleared()                   // 删除按键时发出

    width: 130
    height: 28
    implicitWidth: 130
    implicitHeight: 28
    radius: T.Theme.radiusMedium
    color: captureFocus.activeFocus ? T.Theme.bgCard : T.Theme.fillTertiary
    border.width: root.alert ? 0 : 1
    border.color: T.Theme.separator

    property bool capturing: captureFocus.activeFocus

    Text {
        anchors.fill: parent
        anchors.margins: 6
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
        text: root.capturing && root.sequence === "" ? "按下快捷键..."
              : (root.sequence !== "" ? root.sequence : "-")
        color: root.capturing ? T.Theme.textSecondary : (root.alert ? T.Theme.danger : T.Theme.textPrimary)
        font.pixelSize: T.Theme.fontSizeMedium
        font.family: T.Theme.fontPrimary
        font.weight: T.Theme.fontWeightRegular
    }

    // 冲突时的红色内边框
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: T.Theme.radiusMedium - 1
        color: "transparent"
        border.width: root.alert ? 1 : 0
        border.color: T.Theme.danger
    }

    // 冲突提示（现代化浮层：圆角卡片 + 阴影，hover 时显示）
    Popup {
        id: conflictTip
        x: root.width / 2 - width / 2
        y: root.height + 4
        padding: 1
        implicitHeight: 28
        visible: root.visible && root.alert && root.alertText !== "" && !root.capturing && hoverArea.containsMouse

        contentItem: Text {
            text: root.alertText
            color: T.Theme.danger
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            leftPadding: 12
            rightPadding: 12
            verticalAlignment: Text.AlignVCenter
            height: 26
        }

        background: Rectangle {
            radius: T.Theme.radiusMedium
            color: T.Theme.bgOverlay

            // 内嵌描边，避免边框贴边被裁切
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: T.Theme.radiusMedium - 1
                color: "transparent"
                border.width: 1
                border.color: T.Theme.danger
            }
        }
    }

    FocusScope {
        id: captureFocus
        anchors.fill: parent

        Keys.onPressed: (event) => {
            event.accepted = true

            // Backspace / Delete：删除当前按键
            if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                if (root.sequence !== "") {
                    root.sequence = ""
                    root.alert = false
                    root.alertText = ""
                    root.cleared()
                    root.sequenceCommitted()
                }
                // 删除后立即退出聚焦
                captureFocus.focus = false
                return
            }

            // 收集修饰键
            var mods = []
            if (event.modifiers & Qt.ControlModifier) mods.push("Ctrl")
            if (event.modifiers & Qt.AltModifier) mods.push("Alt")
            if (event.modifiers & Qt.ShiftModifier) mods.push("Shift")
            if (event.modifiers & Qt.MetaModifier) mods.push("Meta")

            var keyText = keyToString(event.key)
            if (keyText === "") return   // 纯修饰键，等待完整组合

            // 自动补全：输入单键（非功能键）且无修饰键时，自动加 Ctrl+Alt
            var isFunc = isFunctionKey(event.key)
            if (mods.length === 0 && !isFunc) {
                mods.push("Ctrl")
                mods.push("Alt")
            }

            if (mods.indexOf(keyText) < 0)
                mods.push(keyText)

            if (mods.length > 0) {
                root.sequence = mods.join("+")
                root.alert = false
                root.alertText = ""
                root.sequenceCommitted()
                // 输入完成后立即退出聚焦
                captureFocus.focus = false
            }
        }
    }

    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        onClicked: captureFocus.forceActiveFocus()
    }

    // 点击窗口其他区域（任意位置）退出聚焦
    // 覆盖整个窗口，z 最高，点击时若位置在自身之外则退出聚焦，事件继续传递
    MouseArea {
        id: outsideCatcher
        visible: root.capturing
        parent: root.Window.window ? root.Window.window.contentItem : root
        anchors.fill: parent
        z: 999
        propagateComposedEvents: true
        onClicked: (mouse) => {
            // 计算点击位置是否在自身矩形内
            var p = root.mapFromItem(outsideCatcher, mouse.x, mouse.y)
            var inside = p.x >= 0 && p.y >= 0 && p.x <= root.width && p.y <= root.height
            if (!inside)
                captureFocus.focus = false
            // 事件继续传递，不拦截下层控件
            mouse.accepted = false
        }
    }

    // 判断是否为功能键（F1-F12、方向键等，不加辅助键）
    function isFunctionKey(k) {
        return (k >= Qt.Key_F1 && k <= Qt.Key_F35) ||
               k === Qt.Key_Escape || k === Qt.Key_Tab ||
               k === Qt.Key_Backtab || k === Qt.Key_Return || k === Qt.Key_Enter ||
               (k >= Qt.Key_Left && k <= Qt.Key_Down) ||
               k === Qt.Key_Home || k === Qt.Key_End ||
               k === Qt.Key_PageUp || k === Qt.Key_PageDown ||
               k === Qt.Key_Insert || k === Qt.Key_Delete ||
               k === Qt.Key_Backspace || k === Qt.Key_Space ||
               k === Qt.Key_Print || k === Qt.Key_Pause ||
               k === Qt.Key_CapsLock || k === Qt.Key_NumLock ||
               k === Qt.Key_ScrollLock
    }

    function keyToString(k) {
        switch (k) {
        case Qt.Key_Control: case Qt.Key_Alt: case Qt.Key_Shift: case Qt.Key_Meta:
            return ""
        case Qt.Key_Escape: return "Esc"
        case Qt.Key_Tab: return "Tab"
        case Qt.Key_Return: case Qt.Key_Enter: return "Enter"
        case Qt.Key_Space: return "Space"
        case Qt.Key_Backspace: return "Backspace"
        case Qt.Key_Delete: return "Delete"
        case Qt.Key_Insert: return "Insert"
        case Qt.Key_Up: return "Up"
        case Qt.Key_Down: return "Down"
        case Qt.Key_Left: return "Left"
        case Qt.Key_Right: return "Right"
        case Qt.Key_Home: return "Home"
        case Qt.Key_End: return "End"
        case Qt.Key_PageUp: return "PageUp"
        case Qt.Key_PageDown: return "PageDown"
        case Qt.Key_F1: return "F1"
        case Qt.Key_F2: return "F2"
        case Qt.Key_F3: return "F3"
        case Qt.Key_F4: return "F4"
        case Qt.Key_F5: return "F5"
        case Qt.Key_F6: return "F6"
        case Qt.Key_F7: return "F7"
        case Qt.Key_F8: return "F8"
        case Qt.Key_F9: return "F9"
        case Qt.Key_F10: return "F10"
        case Qt.Key_F11: return "F11"
        case Qt.Key_F12: return "F12"
        default:
            // 可见字符
            if (k >= 0x20 && k <= 0x7E)
                return String.fromCharCode(k).toUpperCase()
            return ""
        }
    }
}
