import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 苹果风格按钮：primary 为强调色胶囊按钮，否则为浅灰胶囊按钮
Button {
    id: control

    property bool primary: false

    implicitHeight: 28
    implicitWidth: Math.max(56, contentItem.implicitWidth + 28)
    padding: 0

    background: Rectangle {
        radius: height / 2   // 胶囊形
        color: control.enabled
               ? (control.down
                  ? (control.primary ? T.Theme.accentPressed : T.Theme.fillSecondary)
                  : control.hovered
                    ? (control.primary ? T.Theme.accentHover : T.Theme.fillSecondary)
                    : (control.primary ? T.Theme.accent : T.Theme.fillTertiary))
               : T.Theme.fillSecondary
        Behavior on color { ColorAnimation { duration: 150 } }
    }

    contentItem: Text {
        text: control.text
        font.pixelSize: T.Theme.fontSizeMedium
        font.family: T.Theme.fontPrimary
        font.weight: T.Theme.fontWeightMedium
        color: control.enabled
               ? (control.primary ? T.Theme.textOnAccent : T.Theme.accent)
               : T.Theme.textTertiary
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
