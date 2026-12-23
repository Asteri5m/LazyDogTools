import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 滑块：细轨道 + 白色圆形滑块
Slider {
    id: control

    property string configKey: ""   // 关联的配置 key（可选）

    implicitHeight: 20
    implicitWidth: 160
    hoverEnabled: true

    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding + control.availableHeight / 2 - height / 2
        implicitWidth: 180
        implicitHeight: 4
        width: control.availableWidth
        height: implicitHeight
        radius: 2
        color: T.Theme.fillSecondary

        Rectangle {
            width: control.visualPosition * parent.width
            height: parent.height
            radius: 2
            color: control.hovered || control.pressed ? T.Theme.accentHover : T.Theme.accent
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        implicitWidth: 20
        implicitHeight: 20
        radius: width / 2
        color: "#FFFFFF"
        // 1px 内边框：在滑块矩形内部绘制描边，浅色/深色轨道上都清晰可见
        border.width: 1
        border.color: control.pressed
                      ? T.Theme.accentPressed
                      : control.hovered ? T.Theme.accent
                                        : (T.Theme.isDark ? "#8E8E93" : "#C6C6C8")
        antialiasing: true

        // hover / 按下时轻微放大，并平滑过渡
        scale: control.pressed ? 1.18 : (control.hovered ? 1.1 : 1.0)
        Behavior on scale {
            NumberAnimation {
                duration: 140
                easing.type: Easing.OutCubic
            }
        }
        Behavior on border.color {
            ColorAnimation { duration: 120 }
        }
    }
}
