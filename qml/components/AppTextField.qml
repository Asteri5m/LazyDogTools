import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 单行输入框：浅灰填充，聚焦时显示强调色边框
TextField {
    id: control
    ContextMenu.menu: TextContextMenu { editor: control }

    implicitHeight: 32
    implicitWidth: 220
    leftPadding: 12
    rightPadding: 12
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    placeholderTextColor: T.Theme.textTertiary
    color: T.Theme.textPrimary
    selectionColor: T.Theme.accent
    selectedTextColor: T.Theme.textOnAccent
    selectByMouse: true
    font.family: T.Theme.fontPrimary
    font.pixelSize: T.Theme.fontSizeMedium

    background: Rectangle {
        radius: T.Theme.radiusMedium
        color: T.Theme.fillTertiary
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? T.Theme.accent : T.Theme.separator
    }
}
