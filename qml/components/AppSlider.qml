import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 苹果风格滑块：细轨道 + 白色圆形滑块（带阴影）
Slider {
    id: control

    property string configKey: ""   // 关联的配置 key（可选）

    implicitHeight: 20
    implicitWidth: 160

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
            color: T.Theme.accent
        }
    }

    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: control.topPadding + control.availableHeight / 2 - height / 2
        implicitWidth: 20
        implicitHeight: 20
        radius: 10
        color: "#FFFFFF"
        // 柔和阴影
        layer.enabled: true
    }
}
