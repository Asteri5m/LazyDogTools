import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 颜色圆点选项组：每个选项是一个颜色预览圆，选中项带圆环标记
Row {
    id: root

    // 颜色列表（color 数组）
    property var colors: []
    // 当前选中索引
    property int currentIndex: 0
    // 选中变化信号
    signal activated(int index)

    spacing: 10

    Repeater {
        model: root.colors.length

        delegate: Item {
            width: 26
            height: 26

            // 选中圆环（外圈）
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: index === root.currentIndex
                              ? T.Theme.accent
                              : "transparent"
            }

            // 颜色圆点
            Rectangle {
                anchors.centerIn: parent
                width: 18
                height: 18
                radius: 9
                color: root.colors[index]
                // 选中时圆点稍微缩小，形成圆环效果
                scale: index === root.currentIndex ? 0.85 : 1.0
                Behavior on scale { NumberAnimation { duration: 150 } }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (root.currentIndex !== index) {
                        root.currentIndex = index
                        root.activated(index)
                    }
                }
            }
        }
    }
}
