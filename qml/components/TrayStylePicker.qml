import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T

// 托盘电量显示风格选择器：直接用样式预览（数字 75）作为选项按钮
Row {
    id: root

    property string currentStyle: "圆形数字"
    readonly property var styles: [
        { key: "圆形数字", label: "圆形数字" },
        { key: "圆角数字", label: "圆角数字" },
        { key: "纯数字", label: "纯数字" },
        { key: "设备+数字", label: "设备+数字" },
        { key: "底部电量条", label: "底部电量条" },
        { key: "环形电量条", label: "环形电量条" }
    ]
    signal styleActivated(string style)

    spacing: 8

    function reload() {
        currentStyle = BatteryHelper.queryConfig("托盘显示风格") || "圆形数字"
    }

    Component.onCompleted: reload()

    Connections {
        target: BatteryHelper
        function onConfigChanged(key, value) {
            if (key === "托盘显示风格")
                root.reload()
        }
    }

    Repeater {
        model: root.styles

        delegate: Item {
            id: option

            width: 40
            height: 40

            readonly property bool selected: root.currentStyle === modelData.key
            readonly property bool hovered: mouseArea.containsMouse
            // 预览使用健康色（75% >= 60%），与托盘图标 75% 时的填充色一致
            readonly property color fillColor: "#42C98A"
            readonly property string fillHex: "#42C98A"
            // 与托盘图标轨道色 QColor(128,128,128,120) 一致
            readonly property color trackColor: "#78808080"
            readonly property string trackCss: "rgba(128,128,128,0.47)"

            // 选项底板：选中强调色描边，hover 轻微放大
            Rectangle {
                anchors.fill: parent
                radius: T.Theme.radiusMedium
                color: option.selected
                       ? T.Theme.bgCard
                       : option.hovered ? T.Theme.fillSecondary : T.Theme.fillTertiary
                border.width: option.selected ? 2 : 1
                border.color: option.selected
                              ? T.Theme.accent
                              : option.hovered ? T.Theme.separatorOpaque : T.Theme.separator
                scale: option.hovered && !option.selected ? 1.05 : 1.0

                Behavior on scale {
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }
                Behavior on color { ColorAnimation { duration: 120 } }
                Behavior on border.color { ColorAnimation { duration: 120 } }
            }

            // 预览样式（统一使用数字 75；几何与 BatteryHelper::renderTrayIcon 的 64 单位画布按 28/64 等比缩放）
            Item {
                anchors.centerIn: parent
                width: 28
                height: 28

                // 圆形数字 / 圆角数字
                Rectangle {
                    visible: modelData.key === "圆形数字" || modelData.key === "圆角数字"
                    anchors.centerIn: parent
                    width: 26.25
                    height: 26.25
                    radius: modelData.key === "圆形数字" ? 13.125 : 3.9375
                    color: option.fillColor

                    Text {
                        anchors.centerIn: parent
                        text: "75"
                        color: "#111827"
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: 19
                        font.weight: Font.Normal
                        renderType: Text.QtRendering
                    }
                }

                // 纯数字
                Text {
                    visible: modelData.key === "纯数字"
                    anchors.centerIn: parent
                    text: "75"
                    color: option.fillColor
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: 23
                    font.weight: Font.Bold
                    renderType: Text.QtRendering
                }

                // 设备 + 数字
                Item {
                    visible: modelData.key === "设备+数字"
                    anchors.fill: parent

                    Item {
                        x: 5.25
                        y: 0
                        width: 17.5
                        height: 17.5

                        Image {
                            id: deviceNumIcon
                            anchors.fill: parent
                            source: "qrc:/ico/mouse.svg"
                            sourceSize: Qt.size(18, 18)
                            fillMode: Image.PreserveAspectFit
                            visible: false
                        }
                        ColorOverlay {
                            anchors.fill: parent
                            source: deviceNumIcon
                            color: option.fillColor
                        }
                    }

                    Rectangle {
                        x: 0.875
                        y: 17.5
                        width: 26.25
                        height: 10.5
                        radius: 3.0625
                        color: option.fillColor

                        Text {
                            anchors.centerIn: parent
                            text: "75"
                            color: "#111827"
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            renderType: Text.QtRendering
                        }
                    }
                }

                // 底部电量条
                Item {
                    visible: modelData.key === "底部电量条"
                    anchors.fill: parent

                    Item {
                        x: 3.5
                        y: 0
                        width: 21
                        height: 21

                        Image {
                            id: bottomBarIcon
                            anchors.fill: parent
                            source: "qrc:/ico/mouse.svg"
                            sourceSize: Qt.size(21, 21)
                            fillMode: Image.PreserveAspectFit
                            visible: false
                        }
                        ColorOverlay {
                            anchors.fill: parent
                            source: bottomBarIcon
                            color: option.fillColor
                        }
                    }

                    Rectangle {
                        x: 0.875
                        y: 21.875
                        width: 26.25
                        height: 5.25
                        radius: 2.625
                        color: option.trackColor

                        Rectangle {
                            width: parent.width * 0.75
                            height: parent.height
                            radius: 2.625
                            color: option.fillColor
                        }
                    }
                }

                // 环形电量条
                Item {
                    visible: modelData.key === "环形电量条"
                    anchors.fill: parent

                    Canvas {
                        id: ringPreview
                        anchors.fill: parent

                        property string trackCss: option.trackCss
                        property string fillCss: option.fillHex

                        onTrackCssChanged: requestPaint()
                        onFillCssChanged: requestPaint()

                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)

                            var cx = width / 2
                            var cy = height / 2
                            var radius = 11.8125
                            ctx.lineWidth = 3.5
                            ctx.lineCap = "round"

                            ctx.strokeStyle = trackCss
                            ctx.beginPath()
                            ctx.arc(cx, cy, radius, 0, Math.PI * 2)
                            ctx.stroke()

                            ctx.strokeStyle = fillCss
                            ctx.beginPath()
                            ctx.arc(cx, cy, radius, -Math.PI / 2,
                                    -Math.PI / 2 + Math.PI * 2 * 0.75)
                            ctx.stroke()
                        }
                    }

                    Item {
                        anchors.centerIn: parent
                        width: 16.625
                        height: 16.625

                        Image {
                            id: ringDeviceIcon
                            anchors.fill: parent
                            source: "qrc:/ico/mouse.svg"
                            sourceSize: Qt.size(17, 17)
                            fillMode: Image.PreserveAspectFit
                            visible: false
                        }
                        ColorOverlay {
                            anchors.fill: parent
                            source: ringDeviceIcon
                            color: option.fillColor
                        }
                    }
                }
            }

            MouseArea {
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor

                onClicked: {
                    if (!option.selected) {
                        root.styleActivated(modelData.key)
                        BatteryHelper.setConfig("托盘显示风格", modelData.key)
                    }
                }
            }

            // 自定义样式提示悬浮窗
            ToolTip {
                id: styleTooltip
                visible: mouseArea.containsMouse
                delay: 450
                padding: 8
                text: modelData.label

                background: Rectangle {
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgOverlay
                    border.width: 1
                    border.color: T.Theme.separator
                }

                contentItem: RowLayout {
                    spacing: 6

                    Rectangle {
                        Layout.preferredWidth: 6
                        Layout.preferredHeight: 6
                        Layout.alignment: Qt.AlignVCenter
                        radius: 3
                        color: T.Theme.accent
                    }

                    Text {
                        Layout.alignment: Qt.AlignVCenter
                        text: styleTooltip.text
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        font.weight: T.Theme.fontWeightMedium
                        renderType: Text.QtRendering
                    }
                }
            }
        }
    }
}
