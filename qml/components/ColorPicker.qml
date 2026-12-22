import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 颜色选择器：替代 ColorPickerWidget（简化版，点击弹出预设色板）
Item {
    id: root

    property color color: "#2F7CF6"

    implicitWidth: 110
    implicitHeight: 28

    // 显示当前颜色的按钮
    Rectangle {
        anchors.fill: parent
        radius: T.Theme.radiusMedium
        color: root.color
        border.width: 1
        border.color: T.Theme.separator

        Text {
            anchors.centerIn: parent
            text: root.color.toString().toUpperCase()
            color: root.color.hslLightness > 0.6 ? "#111827" : "#FFFFFF"
            font.pixelSize: T.Theme.fontSizeMedium
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
        }

        MouseArea {
            anchors.fill: parent
            onClicked: colorPopup.open()
        }
    }

    // 预设色板弹窗
    Popup {
        id: colorPopup
        x: 0
        y: root.height + 4
        width: 200
        padding: 10

        background: Rectangle {
            radius: T.Theme.radiusMedium
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        contentItem: Grid {
            columns: 8
            spacing: 4
            property var colorPalette: [
                "#FF0000", "#FF6D00", "#FFEB3B", "#00C853", "#00BCD4", "#2F7CF6", "#AA00FF", "#E91E63",
                "#607D8B", "#1A1A2E", "#FF6D00", "#AA00FF", "#00BCD4", "#E91E63", "#00C853", "#795548",
                "#FFFFFF", "#CCCCCC", "#888888", "#444444", "#000000", "#2F7CF6", "#1F6AE6", "#00A844"
            ]

            Repeater {
                model: parent.colorPalette
                Rectangle {
                    width: 18
                    height: 18
                    radius: 9
                    color: modelData
                    border.width: 1
                    border.color: T.Theme.separator
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            root.color = modelData
                            colorPopup.close()
                        }
                    }
                }
            }
        }
    }
}
