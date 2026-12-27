import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 输入框右键菜单：替换 Qt 自带的原生样式菜单，外观与下拉菜单一致
// 用法：在 TextField / TextArea 中设置 ContextMenu.menu: TextContextMenu { editor: 输入框 id }
Menu {
    id: menu

    required property Item editor

    readonly property bool editable: !editor.readOnly
    readonly property bool hasSelection: editor.selectedText.length > 0
    // 密码框不允许复制或剪切（多行输入框没有 echoMode）
    readonly property bool copyable: hasSelection
            && (editor.echoMode === undefined || editor.echoMode === TextInput.Normal)

    // 与其他弹出层一样在窗口内显示，圆角和配色才能保持一致
    popupType: Popup.Item
    margins: 6
    padding: 4
    implicitWidth: 176

    // 右键未聚焦的输入框时先聚焦；菜单打开期间保留选区，否则多行输入框下次右键时选区会丢失
    onAboutToShow: {
        editor.persistentSelection = true
        if (!editor.activeFocus)
            editor.forceActiveFocus(Qt.MouseFocusReason)
    }

    // 关闭后把焦点还给输入框，粘贴后可以接着输入；
    // 点击其他输入框时菜单先关闭，之后由对方正常取得焦点
    onClosed: {
        if (editor.visible && editor.enabled && !editor.activeFocus)
            editor.forceActiveFocus(Qt.PopupFocusReason)
        editor.persistentSelection = false
    }

    // 切换到其他窗口时收起
    Connections {
        target: menu.editor.Window.window
        function onActiveChanged() {
            if (!menu.editor.Window.active)
                menu.close()
        }
    }

    component EditItem: MenuItem {
        id: item

        property string shortcutText: ""
        // 不可用时只置灰并拦截点击，不设 enabled: false，否则悬停高亮会跳过该项
        property bool usable: true

        implicitWidth: 168
        implicitHeight: 30
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0

        contentItem: Text {
            text: item.text
            color: item.usable ? T.Theme.textPrimary : T.Theme.textTertiary
            font.family: T.Theme.fontPrimary
            font.pixelSize: T.Theme.fontSizeMedium
            verticalAlignment: Text.AlignVCenter

            Text {
                anchors.right: parent.right
                height: parent.height
                text: item.shortcutText
                color: T.Theme.textTertiary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeSmall
                verticalAlignment: Text.AlignVCenter
            }
        }
        indicator: null
        arrow: null

        Keys.onPressed: (event) => {
            if (!item.usable && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                                 || event.key === Qt.Key_Space))
                event.accepted = true
        }

        MouseArea {
            anchors.fill: parent
            enabled: !item.usable
            acceptedButtons: Qt.AllButtons
        }

        background: Rectangle {
            // 内圆角 + 弹出层内边距 = 外圆角
            radius: T.Theme.radiusLarge - T.Theme.paddingSmall
            color: item.highlighted ? T.Theme.fillTertiary : "transparent"
        }
    }

    component EditSeparator: MenuSeparator {
        topPadding: 4
        bottomPadding: 4
        leftPadding: 10
        rightPadding: 10
        contentItem: Rectangle {
            implicitHeight: 1
            color: T.Theme.separator
        }
        background: null
    }

    EditItem {
        text: "撤销"
        shortcutText: "Ctrl+Z"
        usable: menu.editable && menu.editor.canUndo
        onTriggered: menu.editor.undo()
    }
    EditItem {
        text: "重做"
        shortcutText: "Ctrl+Y"
        usable: menu.editable && menu.editor.canRedo
        onTriggered: menu.editor.redo()
    }

    EditSeparator {}

    EditItem {
        text: "剪切"
        shortcutText: "Ctrl+X"
        usable: menu.editable && menu.copyable
        onTriggered: menu.editor.cut()
    }
    EditItem {
        text: "复制"
        shortcutText: "Ctrl+C"
        usable: menu.copyable
        onTriggered: menu.editor.copy()
    }
    EditItem {
        text: "粘贴"
        shortcutText: "Ctrl+V"
        usable: menu.editable && menu.editor.canPaste
        onTriggered: menu.editor.paste()
    }
    EditItem {
        text: "删除"
        shortcutText: "Del"
        usable: menu.editable && menu.hasSelection
        onTriggered: menu.editor.remove(menu.editor.selectionStart, menu.editor.selectionEnd)
    }

    EditSeparator {}

    EditItem {
        text: "全选"
        shortcutText: "Ctrl+A"
        usable: menu.editor.length > 0
        onTriggered: menu.editor.selectAll()
    }

    background: Rectangle {
        radius: T.Theme.radiusLarge
        color: T.Theme.bgOverlay
        border.width: 1
        border.color: T.Theme.separator

        // 拦截菜单上的右键，避免穿透到下方的输入框再弹出一个菜单
        ContextMenu.onRequested: {}
    }
}
