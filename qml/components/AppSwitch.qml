import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// iOS 风格开关：强调色圆角开关，滑块 hover 拉伸微交互
Switch {
    id: control

    property string configKey: ""   // 关联的配置 key（可选）

    implicitWidth: 40
    implicitHeight: 22

    indicator: Rectangle {
        implicitWidth: 40
        implicitHeight: 22
        radius: height / 2
        color: control.checked ? T.Theme.accent : T.Theme.switchOff

        Behavior on color { ColorAnimation { duration: 200 } }

        // 滑块
        Rectangle {
            id: thumb

            // 目标宽度：hover 拉伸（22），默认（18）
            property real targetWidth: control.hovered ? 22 : 18

            width: targetWidth
            height: 18
            radius: 9
            color: "#FFFFFF"

            // 位置：开启时贴右，关闭时贴左（基于目标宽度计算，与宽度动画同步）
            x: control.checked ? parent.width - targetWidth - 2 : 2
            y: (parent.height - height) / 2

            // 宽度动画（hover 拉伸 / 移出回弹）
            Behavior on width {
                NumberAnimation {
                    duration: 180
                    easing.type: Easing.OutCubic
                }
            }

            // 位置动画（开关切换 / hover 拉伸时保持贴合）
            Behavior on x {
                NumberAnimation {
                    duration: 180
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    contentItem: Item {}
}
