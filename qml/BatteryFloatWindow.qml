import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T

// 电量助手悬浮窗：置顶显示在线设备电量，支持拖动并记住位置
Window {
    id: root

    visible: false
    color: "transparent"
    // 显示层级：置顶 / 正常 / 底层 / 桌面（底层+不抢焦点）；
    // 点击穿透开启时叠加透明输入标志，鼠标事件直达下层窗口
    flags: Qt.Tool | Qt.FramelessWindowHint
           | (root.displayLevel === "置顶" ? Qt.WindowStaysOnTopHint : 0)
           | (root.displayLevel === "底层" ? Qt.WindowStaysOnBottomHint : 0)
           | (root.displayLevel === "桌面"
              ? (Qt.WindowStaysOnBottomHint | Qt.WindowDoesNotAcceptFocus) : 0)
           | (root.clickThrough ? Qt.WindowTransparentForInput : 0)
    // 独立顶层工具窗口：断开与首选项窗口的 transient parent 关系，
    // 避免首选项窗口隐藏时系统把悬浮窗一起隐藏
    transientParent: null
    width: 236

    property var deviceList: []
    property string positionMode: "右上"
    property string displayLevel: "置顶"
    property bool clickThrough: false
    property real contentOpacity: 1.0
    property real backgroundAlpha: 0.7
    property string floatFont: "默认"
    property int floatFontSize: 13
    // 电量助手主窗口的管理对象，悬浮窗跟随主窗口所在屏幕定位
    property var anchorHost: null
    readonly property var anchorWindow: anchorHost ? anchorHost.window : null

    height: Math.max(44, cardColumn.implicitHeight + 20)

    function typeIcon(type) {
        switch (type) {
        case "mouse": return "qrc:/ico/mouse.svg"
        case "keyboard": return "qrc:/ico/keyboard.svg"
        case "headset": return "qrc:/ico/headphone.svg"
        case "gamepad": return "qrc:/ico/gamepad.svg"
        default: return "qrc:/ico/battery.svg"
        }
    }

    function batteryColor(level) {
        if (level < 0) return T.Theme.textTertiary
        if (level <= 15) return "#FF453A"
        if (level <= 30) return "#FF9F0A"
        return "#34C759"
    }

    // 从配置与后端重新加载悬浮窗状态
    function reload() {
        deviceList = BatteryHelper.floatingDevices()

        positionMode = BatteryHelper.queryConfig("悬浮窗位置") || "右上"
        displayLevel = BatteryHelper.queryConfig("悬浮窗显示层级") || "置顶"
        clickThrough = BatteryHelper.queryConfig("悬浮窗点击穿透") === "true"

        var opacityValue = parseInt(BatteryHelper.queryConfig("悬浮窗透明度"))
        contentOpacity = isNaN(opacityValue) ? 1.0 : Math.max(0.2, Math.min(1.0, opacityValue / 100))

        var bgValue = parseInt(BatteryHelper.queryConfig("悬浮窗背景透明度"))
        backgroundAlpha = isNaN(bgValue) ? 0.7 : Math.max(0.0, Math.min(1.0, bgValue / 100))

        floatFont = BatteryHelper.queryConfig("悬浮窗字体") || "默认"
        var fontSizeValue = parseInt(BatteryHelper.queryConfig("悬浮窗字号"))
        floatFontSize = isNaN(fontSizeValue) ? 13 : Math.max(10, Math.min(28, fontSizeValue))

        var enabled = BatteryHelper.active
                && BatteryHelper.queryConfig("悬浮窗") === "true"
                && deviceList.length > 0
        if (visible !== enabled)
            visible = enabled
        if (enabled && !dragArea.pressed)
            Qt.callLater(applyPosition)
    }

    function applyPosition() {
        // 以电量助手窗口所在屏幕的可用工作区为基准定位，兼容多显示器场景
        // 主窗口已关闭时，使用它最后所在的屏幕
        var geo = anchorWindow ? AcrylicBackend.windowAvailableGeometry(anchorWindow)
                               : AcrylicBackend.availableGeometryAt(anchorHost ? anchorHost.lastGeometry
                                                                               : Qt.rect(0, 0, 0, 0))
        var left = geo.x
        var top = geo.y
        var right = geo.x + geo.width
        var bottom = geo.y + geo.height
        if (positionMode === "自定义") {
            var customX = Number(BatteryHelper.queryConfig("悬浮窗X"))
            var customY = Number(BatteryHelper.queryConfig("悬浮窗Y"))
            if (!isNaN(customX) && !isNaN(customY)) {
                x = customX
                y = customY
                return
            }
        }
        switch (positionMode) {
        case "左上":
            x = left + 24
            y = top + 72
            break
        case "左下":
            x = left + 24
            y = bottom - height - 72
            break
        case "右下":
            x = right - width - 24
            y = bottom - height - 72
            break
        default:
            x = right - width - 24
            y = top + 72
        }
    }

    Component.onCompleted: reload()

    onWidthChanged: if (visible && !dragArea.pressed) Qt.callLater(applyPosition)
    onHeightChanged: if (visible && !dragArea.pressed) Qt.callLater(applyPosition)

    Connections {
        target: BatteryHelper
        function onDevicesChanged() { root.reload() }
        function onConfigChanged(key, value) { root.reload() }
        function onActiveChanged() { root.reload() }
    }

    // 电量助手窗口跨屏移动或重新显示时，按新屏幕重新定位悬浮窗
    Connections {
        target: root.anchorWindow
        function onScreenChanged() {
            if (root.visible && !dragArea.pressed)
                Qt.callLater(root.applyPosition)
        }
        function onVisibleChanged(windowVisible) {
            if (windowVisible && root.visible && !dragArea.pressed)
                Qt.callLater(root.applyPosition)
        }
    }

    Item {
        id: contentRoot
        anchors.fill: parent
        opacity: root.contentOpacity

        Rectangle {
            id: card
            anchors.fill: parent
            radius: T.Theme.radiusLarge
            color: Qt.rgba(T.Theme.bgCard.r, T.Theme.bgCard.g, T.Theme.bgCard.b, root.backgroundAlpha)
            border.width: 1
            border.color: Qt.rgba(T.Theme.separator.r, T.Theme.separator.g, T.Theme.separator.b,
                                   Math.min(1.0, root.backgroundAlpha + 0.25))

            ColumnLayout {
                id: cardColumn
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6

                Repeater {
                    model: root.deviceList

                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Item {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            Layout.alignment: Qt.AlignVCenter

                            Image {
                                id: rowIcon
                                anchors.fill: parent
                                source: root.typeIcon(modelData.type)
                                sourceSize: Qt.size(18, 18)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: parent
                                source: rowIcon
                                color: T.Theme.accent
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            text: modelData.name
                            color: T.Theme.textPrimary
                            font.family: root.floatFont === "默认" ? T.Theme.fontPrimary : root.floatFont
                            font.pixelSize: root.floatFontSize
                            font.weight: T.Theme.fontWeightMedium
                            elide: Text.ElideRight
                            renderType: Text.QtRendering
                        }

                        Text {
                            Layout.alignment: Qt.AlignVCenter
                            text: modelData.battery >= 0 ? modelData.battery + "%" : "--"
                            color: root.batteryColor(modelData.battery)
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: root.floatFontSize
                            font.weight: T.Theme.fontWeightSemibold
                            renderType: Text.QtRendering
                        }
                    }
                }
            }
        }

        // 拖动悬浮窗：以窗口内相对坐标的增量移动窗口，
        // 不依赖 DragHandler 的场景坐标累计（窗口自身移动会导致相对坐标抵消）
        MouseArea {
            id: dragArea
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            property point pressPos: Qt.point(0, 0)
            property real startX: 0
            property real startY: 0

            onPressed: (mouse) => {
                pressPos = Qt.point(mouse.x, mouse.y)
                startX = root.x
                startY = root.y
            }

            onPositionChanged: (mouse) => {
                if (!pressed)
                    return
                root.x += mouse.x - pressPos.x
                root.y += mouse.y - pressPos.y
            }

            onReleased: (mouse) => {
                if (Math.abs(root.x - startX) >= 3 || Math.abs(root.y - startY) >= 3) {
                    BatteryHelper.setConfig("悬浮窗位置", "自定义")
                    BatteryHelper.setConfig("悬浮窗X", Math.round(root.x))
                    BatteryHelper.setConfig("悬浮窗Y", Math.round(root.y))
                }
            }
        }
    }
}
