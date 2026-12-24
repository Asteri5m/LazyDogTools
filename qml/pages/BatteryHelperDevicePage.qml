import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 电量助手：设备列表页（卡片 / 列表两种展示方式）
Item {
    id: root

    property var deviceList: []
    property bool cardMode: BatteryHelper.queryConfig("显示方式") !== "列表"
    property string currentDeviceId: ""
    // 设备设置对话框是否打开（用于窗口级模态遮罩）
    property bool modalActive: false
    readonly property real pixelSnapDpr: Screen.devicePixelRatio

    // 把滚动列表内容的顶边对齐到物理像素网格，避免高 DPI 下图标边缘闪烁
    function pixelSnapOffset(flickable) {
        if (!flickable)
            return 0
        var dpr = root.pixelSnapDpr > 0 ? root.pixelSnapDpr : 1
        var p = flickable.parent
        var baseY = p ? p.mapToItem(null, flickable.x, flickable.y).y : flickable.y
        var top = (baseY - flickable.contentY) * dpr
        return (Math.round(top) - top) / dpr
    }

    function refreshDevices() {
        deviceList = BatteryHelper.devices()
    }

    function openDeviceDialog(id) {
        currentDeviceId = id
        deviceDialog.reload()
        modalActive = true
        deviceDialog.open()
    }

    // 取消名称输入框的聚焦
    function clearNameFocus() {
        if (nameField.activeFocus)
            deviceDialog.contentItem.forceActiveFocus()
    }

    // 点击模态遮罩时的提示微交互
    function showModalHint() {
        clearNameFocus()
        deviceDialog.showModalHint()
    }

    function typeIcon(type) {
        switch (type) {
        case "mouse": return "qrc:/ico/mouse.svg"
        case "keyboard": return "qrc:/ico/keyboard.svg"
        case "headset": return "qrc:/ico/headphone.svg"
        case "gamepad": return "qrc:/ico/gamepad.svg"
        default: return "qrc:/ico/battery.svg"
        }
    }

    function typeName(type) {
        switch (type) {
        case "mouse": return "鼠标"
        case "keyboard": return "键盘"
        case "headset": return "耳机"
        case "gamepad": return "手柄"
        default: return "外设"
        }
    }

    function batteryText(level) {
        return level >= 0 ? level + "%" : "--"
    }

    function deviceStateText(device) {
        if (device.unadapted) return "未适配"
        return device.online ? "已连接" : "未连接"
    }

    function deviceActive(device) {
        return device.online || device.unadapted
    }

    function batteryColor(level) {
        if (level < 0) return T.Theme.textTertiary
        if (level <= 15) return "#FF453A"
        if (level <= 30) return "#FF9F0A"
        return "#34C759"
    }

    function batteryRatio(level) {
        if (level < 0) return 0
        return Math.max(0, Math.min(1, level / 100.0))
    }

    Component.onCompleted: refreshDevices()

    Connections {
        target: BatteryHelper
        function onDevicesChanged() { root.refreshDevices() }
        function onConfigChanged(key, value) {
            if (key === "显示方式") {
                root.cardMode = value !== "列表"
                displaySegmented.currentIndex = root.cardMode ? 0 : 1
            }
        }
    }

    // 页面背景表面
    Rectangle {
        anchors.fill: parent
        color: T.Theme.bgSurface
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: T.Theme.marginMedium
        spacing: T.Theme.marginMedium

        // 顶部工具栏
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: "当前设备"
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeLarge
                font.weight: T.Theme.fontWeightSemibold
                renderType: Text.QtRendering
            }

            Text {
                text: root.deviceList.length + " 台"
                color: T.Theme.textSecondary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeSmall
                renderType: Text.QtRendering
                Layout.alignment: Qt.AlignBaseline
            }

            Item { Layout.fillWidth: true }

            C.SegmentedControl {
                id: displaySegmented
                Layout.preferredWidth: 132
                Layout.preferredHeight: 28
                Layout.alignment: Qt.AlignVCenter
                options: ["卡片", "列表"]
                currentIndex: root.cardMode ? 0 : 1
                onActivated: (index) => {
                    BatteryHelper.setConfig("显示方式", index === 0 ? "卡片" : "列表")
                }
            }

            C.IconButton {
                iconSource: "qrc:/ico/refresh.svg"
                iconSize: 16
                hoverRotation: -30
                clickRotation: -360
                onClicked: BatteryHelper.refresh()
            }
        }

        // 设备展示区
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            GridView {
                id: cardView
                anchors.fill: parent
                visible: opacity > 0
                opacity: root.cardMode ? 1.0 : 0.0
                enabled: root.cardMode
                clip: true
                model: root.deviceList
                readonly property int columns: Math.max(1, Math.floor(width / 230))
                cellWidth: width / columns
                cellHeight: 132
                cacheBuffer: 300
                boundsBehavior: Flickable.OvershootBounds
                flickDeceleration: 1500
                maximumFlickVelocity: 4000
                transform: [
                    Translate { y: root.pixelSnapOffset(cardView) },
                    Translate {
                        y: root.cardMode ? 0 : -6
                        Behavior on y {
                            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                        }
                    }
                ]
                // 卡片/列表切换时淡入淡出并轻微位移
                Behavior on opacity {
                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                }

                delegate: Item {
                    id: cardDelegate
                    width: cardView.cellWidth
                    height: cardView.cellHeight
                    opacity: root.deviceActive(modelData) ? 1.0 : 0.55
                    readonly property bool hovered: cardMouse.containsMouse
                    scale: hovered ? 1.01 : 1.0
                    // hover 时轻微放大并上浮
                    transform: Translate {
                        y: hovered ? -2 : 0
                        Behavior on y {
                            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                        }
                    }

                    Behavior on scale {
                        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                    }

                    Rectangle {
                        id: cardRect
                        anchors.fill: parent
                        anchors.margins: 5
                        radius: T.Theme.radiusLarge
                        color: T.Theme.bgCard
                        border.width: 1
                        border.color: T.Theme.separator

                        // 悬停时卡片背景的柔和顶部高光
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: Math.max(0, cardRect.radius - 1)
                            opacity: cardDelegate.hovered ? 1 : 0
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.14)
                                }
                                GradientStop {
                                    position: 0.55
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.04)
                                }
                                GradientStop {
                                    position: 1.0
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.0)
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                            }
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Rectangle {
                                    width: 32
                                    height: 32
                                    radius: T.Theme.radiusMedium
                                    color: T.Theme.fillTertiary
                                    Layout.alignment: Qt.AlignVCenter

                                    Image {
                                        id: cardTypeIcon
                                        anchors.centerIn: parent
                                        width: 18
                                        height: 18
                                        source: root.typeIcon(modelData.type)
                                        sourceSize: Qt.size(18, 18)
                                        fillMode: Image.PreserveAspectFit
                                        visible: false
                                    }
                                    ColorOverlay {
                                        anchors.fill: cardTypeIcon
                                        source: cardTypeIcon
                                        color: T.Theme.accent
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.name
                                        color: T.Theme.textPrimary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeMedium
                                        font.weight: T.Theme.fontWeightMedium
                                        elide: Text.ElideRight
                                        renderType: Text.QtRendering
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: root.typeName(modelData.type) + " · " + modelData.connection
                                        color: T.Theme.textSecondary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeSmall
                                        elide: Text.ElideRight
                                        renderType: Text.QtRendering
                                    }
                                }

                                Text {
                                    Layout.alignment: Qt.AlignVCenter
                                    text: root.batteryText(modelData.battery)
                                    color: root.batteryColor(modelData.battery)
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeXLarge
                                    font.weight: T.Theme.fontWeightSemibold
                                    renderType: Text.QtRendering
                                }
                            }

                            // 电量条
                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 6
                                radius: 3
                                color: T.Theme.fillSecondary

                                Rectangle {
                                    height: parent.height
                                    radius: 3
                                    width: parent.width * root.batteryRatio(modelData.battery)
                                    color: root.batteryColor(modelData.battery)
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: modelData.online ? "#34C759" : T.Theme.textTertiary
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: root.deviceStateText(modelData)
                                    color: T.Theme.textSecondary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    renderType: Text.QtRendering
                                }
                                Text {
                                    visible: !modelData.visible
                                    text: "列表中隐藏"
                                    color: T.Theme.textTertiary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    renderType: Text.QtRendering
                                }
                            }
                        }

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openDeviceDialog(modelData.id)
                        }
                    }
                }
            }

            ListView {
                id: deviceListView
                anchors.fill: parent
                visible: opacity > 0
                opacity: root.cardMode ? 0.0 : 1.0
                enabled: !root.cardMode
                clip: true
                // 行内顶部 5px 偏移由 delegate 提供，此处间距配合保持原有行间 6px 间隔
                spacing: 1
                cacheBuffer: 300
                model: root.deviceList
                boundsBehavior: Flickable.OvershootBounds
                flickDeceleration: 1500
                maximumFlickVelocity: 4000
                transform: [
                    Translate { y: root.pixelSnapOffset(deviceListView) },
                    Translate {
                        y: root.cardMode ? 6 : 0
                        Behavior on y {
                            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                        }
                    }
                ]
                // 卡片/列表切换时淡入淡出并轻微位移
                Behavior on opacity {
                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                }

                delegate: Item {
                    id: listDelegate
                    width: deviceListView.width
                    height: 69
                    opacity: root.deviceActive(modelData) ? 1.0 : 0.55
                    readonly property bool hovered: rowMouse.containsMouse
                    scale: hovered ? 1.01 : 1.0
                    // hover 时与卡片一致的轻微放大上浮
                    transform: Translate {
                        y: hovered ? -2 : 0
                        Behavior on y {
                            NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                        }
                    }

                    Behavior on scale {
                        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                    }

                    Rectangle {
                        id: listRow
                        anchors.fill: parent
                        // 与卡片模式的 5px 外边距对齐，切换视图时左右上角保持一致
                        anchors.leftMargin: 5
                        anchors.rightMargin: 5
                        anchors.topMargin: 5
                        radius: T.Theme.radiusLarge - T.Theme.paddingSmall
                        color: T.Theme.bgCard
                        border.width: 1
                        border.color: T.Theme.separator

                        // 悬停时行背景的柔和顶部高光
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: Math.max(0, listRow.radius - 1)
                            opacity: listDelegate.hovered ? 1 : 0
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.14)
                                }
                                GradientStop {
                                    position: 0.55
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.04)
                                }
                                GradientStop {
                                    position: 1.0
                                    color: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                                   T.Theme.accent.b, 0.0)
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 10

                            Rectangle {
                                width: 32
                                height: 32
                                radius: T.Theme.radiusMedium
                                color: T.Theme.fillTertiary
                                Layout.alignment: Qt.AlignVCenter

                                Image {
                                    id: listTypeIcon
                                    anchors.centerIn: parent
                                    width: 18
                                    height: 18
                                    source: root.typeIcon(modelData.type)
                                    sourceSize: Qt.size(18, 18)
                                    fillMode: Image.PreserveAspectFit
                                    visible: false
                                }
                                ColorOverlay {
                                    anchors.fill: listTypeIcon
                                    source: listTypeIcon
                                    color: T.Theme.accent
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 1

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    color: T.Theme.textPrimary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    font.weight: T.Theme.fontWeightMedium
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: root.typeName(modelData.type) + " · " + modelData.connection
                                          + " · " + root.deviceStateText(modelData)
                                    color: T.Theme.textSecondary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                            }

                            Rectangle {
                                Layout.preferredWidth: 120
                                Layout.preferredHeight: 6
                                Layout.alignment: Qt.AlignVCenter
                                radius: 3
                                color: T.Theme.fillSecondary

                                Rectangle {
                                    height: parent.height
                                    radius: 3
                                    width: parent.width * root.batteryRatio(modelData.battery)
                                    color: root.batteryColor(modelData.battery)
                                }
                            }

                            Text {
                                Layout.preferredWidth: 46
                                Layout.alignment: Qt.AlignVCenter
                                horizontalAlignment: Text.AlignRight
                                text: root.batteryText(modelData.battery)
                                color: root.batteryColor(modelData.battery)
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeLarge
                                font.weight: T.Theme.fontWeightSemibold
                                renderType: Text.QtRendering
                            }
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openDeviceDialog(modelData.id)
                        }
                    }
                }
            }

            // 空状态
            Text {
                anchors.centerIn: parent
                visible: root.deviceList.length === 0
                horizontalAlignment: Text.AlignHCenter
                text: "暂无外设\n请连接无线鼠标、键盘、耳机或手柄\n设备连接后会自动出现在这里"
                color: T.Theme.textTertiary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeMedium
                lineHeight: 1.3
                renderType: Text.QtRendering
            }
        }
    }

    // ===== 设备二级配置对话框 =====
    Dialog {
        id: deviceDialog
        parent: Overlay.overlay
        width: 440
        height: 520
        modal: false
        focus: true
        padding: 0
        closePolicy: Popup.CloseOnEscape

        property var deviceInfo: ({})
        property string editName: ""
        property bool editVisible: true
        property bool editFloat: true
        property bool editTrayMultiple: true
        property int editThresholdIndex: 0
        property int editTypeIndex: 0
        property real shakeOffset: 0
        property bool diagnosticBusy: false
        property bool diagnosticOk: false
        property string diagnosticMessage: ""

        readonly property int dialogBattery: deviceInfo.battery !== undefined ? deviceInfo.battery : -1
        readonly property var thresholdOptions: ["跟随全局", "10%", "15%", "20%", "25%", "30%", "40%"]
        readonly property var typeOptions: ["自动识别", "鼠标", "键盘", "耳机", "手柄"]
        readonly property var typeValues: ["", "mouse", "keyboard", "headset", "gamepad"]

        property real centerX: parent ? Math.round((parent.width - width) / 2) : 0
        property real centerY: parent ? Math.round((parent.height + T.Theme.titlebarHeight - height) / 2) : 0
        x: centerX + shakeOffset
        y: centerY

        function showModalHint() {
            modalHintAnim.restart()
        }

        // 点击模态遮罩时的提示微交互：对话框水平轻抖
        SequentialAnimation {
            id: modalHintAnim
            NumberAnimation { target: deviceDialog; property: "shakeOffset"; to: 8; duration: 45; easing.type: Easing.OutQuad }
            NumberAnimation { target: deviceDialog; property: "shakeOffset"; to: -8; duration: 65; easing.type: Easing.InOutQuad }
            NumberAnimation { target: deviceDialog; property: "shakeOffset"; to: 5; duration: 55; easing.type: Easing.InOutQuad }
            NumberAnimation { target: deviceDialog; property: "shakeOffset"; to: -3; duration: 45; easing.type: Easing.InOutQuad }
            NumberAnimation { target: deviceDialog; property: "shakeOffset"; to: 0; duration: 40; easing.type: Easing.OutQuad }
        }

        // 入场 / 出场：由底部滑入滑出
        enter: Transition {
            NumberAnimation {
                property: "y"
                from: deviceDialog.parent ? deviceDialog.parent.height : 0
                to: deviceDialog.centerY
                duration: 260
                easing.type: Easing.OutCubic
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "y"
                to: deviceDialog.parent ? deviceDialog.parent.height : 0
                duration: 200
                easing.type: Easing.InCubic
            }
        }

        onClosed: {
            root.modalActive = false
        }

        function reload() {
            deviceInfo = BatteryHelper.deviceData(root.currentDeviceId)
            diagnosticMessage = ""
            diagnosticOk = false
            editName = BatteryHelper.deviceConfig(root.currentDeviceId, "name", "")
            editVisible = BatteryHelper.deviceConfig(root.currentDeviceId, "visible", "true") === "true"
            editFloat = BatteryHelper.deviceConfig(root.currentDeviceId, "floatVisible", "true") === "true"
            editTrayMultiple = BatteryHelper.deviceConfig(root.currentDeviceId, "trayMultipleVisible", "true") === "true"

            var th = BatteryHelper.deviceConfig(root.currentDeviceId, "lowThreshold", "")
            var thIdx = th !== "" ? thresholdOptions.indexOf(th + "%") : 0
            editThresholdIndex = thIdx >= 0 ? thIdx : 0

            var tv = BatteryHelper.deviceConfig(root.currentDeviceId, "type", "")
            var tvIdx = typeValues.indexOf(tv)
            editTypeIndex = tvIdx >= 0 ? tvIdx : 0
            thresholdCombo.currentIndex = editThresholdIndex
            typeCombo.currentIndex = editTypeIndex
        }

        function save() {
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "name", editName)
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "visible", editVisible ? "true" : "false")
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "floatVisible", editFloat ? "true" : "false")
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "trayMultipleVisible",
                                          editTrayMultiple ? "true" : "false")
            var th = editThresholdIndex > 0
                    ? thresholdOptions[editThresholdIndex].replace("%", "") : ""
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "lowThreshold", th)
            BatteryHelper.setDeviceConfig(root.currentDeviceId, "type",
                                          editTypeIndex > 0 ? typeValues[editTypeIndex] : "")
            deviceDialog.accept()
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator

            // 点击对话框内非交互区域时取消名称输入框聚焦
            MouseArea {
                anchors.fill: parent
                onClicked: root.clearNameFocus()
            }
        }

        header: Item {
            implicitHeight: 52

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 18
                spacing: 6

                C.IconButton {
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    Layout.alignment: Qt.AlignVCenter
                    iconSource: "qrc:/ico/back.svg"
                    iconSize: 16
                    hoverScale: 1.1
                    onClicked: deviceDialog.reject()
                }

                Text {
                    Layout.fillWidth: true
                    text: "设备设置"
                    color: T.Theme.textPrimary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.weight: T.Theme.fontWeightSemibold
                    renderType: Text.QtRendering
                }

                C.AppButton {
                    Layout.alignment: Qt.AlignVCenter
                    primary: true
                    text: "保存"
                    onClicked: deviceDialog.save()
                }
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 24
                anchors.topMargin: 8
                anchors.bottomMargin: 20
                spacing: 10

                // 设备概况卡片
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 64
                    radius: T.Theme.radiusLarge
                    color: T.Theme.fillTertiary

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 14
                        spacing: 12

                        Rectangle {
                            width: 36
                            height: 36
                            radius: T.Theme.radiusMedium
                            color: T.Theme.bgCard
                            Layout.alignment: Qt.AlignVCenter

                            Image {
                                id: dialogTypeIcon
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                source: root.typeIcon(deviceDialog.deviceInfo.type || "other")
                                sourceSize: Qt.size(20, 20)
                                fillMode: Image.PreserveAspectFit
                                visible: false
                            }
                            ColorOverlay {
                                anchors.fill: dialogTypeIcon
                                source: dialogTypeIcon
                                color: T.Theme.accent
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: deviceDialog.deviceInfo.name || ""
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.weight: T.Theme.fontWeightMedium
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
                            }
                            Text {
                                Layout.fillWidth: true
                                text: (deviceDialog.deviceInfo.typeName || "外设") + " · "
                                      + (deviceDialog.deviceInfo.connection || "") + " · "
                                      + (deviceDialog.deviceInfo.unadapted ? "未适配"
                                         : deviceDialog.deviceInfo.online ? "已连接" : "未连接")
                                color: T.Theme.textSecondary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeSmall
                                renderType: Text.QtRendering
                            }
                        }

                        Text {
                            Layout.alignment: Qt.AlignVCenter
                            text: root.batteryText(deviceDialog.dialogBattery)
                            color: root.batteryColor(deviceDialog.dialogBattery)
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeLarge
                            font.weight: T.Theme.fontWeightSemibold
                            renderType: Text.QtRendering
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // 自定义名称
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "自定义名称"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        renderType: Text.QtRendering
                    }

                    TextField {
                        id: nameField
                        Layout.fillWidth: true
                        implicitHeight: 36
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 0
                        bottomPadding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        text: deviceDialog.editName
                        placeholderText: "留空则使用设备原始名称"
                        placeholderTextColor: T.Theme.textTertiary
                        color: T.Theme.textPrimary
                        selectionColor: T.Theme.accent
                        selectedTextColor: T.Theme.textOnAccent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        onTextEdited: deviceDialog.editName = text
                        background: Rectangle {
                            radius: T.Theme.radiusMedium
                            color: T.Theme.fillTertiary
                            border.width: nameField.activeFocus ? 2 : 1
                            border.color: nameField.activeFocus ? T.Theme.accent : T.Theme.separator
                        }
                    }
                }

                // 显示开关
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "在设备列表中显示"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                    C.AppSwitch {
                        checked: deviceDialog.editVisible
                        onToggled: {
                            root.clearNameFocus()
                            deviceDialog.editVisible = checked
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "在悬浮窗中显示"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                    C.AppSwitch {
                        checked: deviceDialog.editFloat
                        onToggled: {
                            root.clearNameFocus()
                            deviceDialog.editFloat = checked
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "在多个托盘时显示"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                    C.AppSwitch {
                        checked: deviceDialog.editTrayMultiple
                        onToggled: {
                            root.clearNameFocus()
                            deviceDialog.editTrayMultiple = checked
                        }
                    }
                }

                // 低电量提醒阈值
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "低电量提醒阈值"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                    C.AppComboBox {
                        id: thresholdCombo
                        Layout.preferredWidth: 100
                        model: deviceDialog.thresholdOptions
                        currentIndex: deviceDialog.editThresholdIndex
                        onActivated: (index) => {
                            root.clearNameFocus()
                            deviceDialog.editThresholdIndex = index
                        }
                    }
                }

                // 设备类型
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "设备类型"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                    C.AppComboBox {
                        id: typeCombo
                        Layout.preferredWidth: 100
                        model: deviceDialog.typeOptions
                        currentIndex: deviceDialog.editTypeIndex
                        onActivated: (index) => {
                            root.clearNameFocus()
                            deviceDialog.editTypeIndex = index
                        }
                    }
                }

                // 连接信息（只读）
                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    text: "连接信息  " + (deviceDialog.deviceInfo.connection || "--")
                          + "   ·   VID:PID  " + (deviceDialog.deviceInfo.vidpid || "--")
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    wrapMode: Text.Wrap
                    renderType: Text.QtRendering
                }

                C.Separator { Layout.fillWidth: true }

                // 诊断数据导出（状态与结果原地复用副标题和按钮，不新增布局项）
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3

                        RowLayout {
                            spacing: 6

                            Item {
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                Layout.alignment: Qt.AlignVCenter

                                Image {
                                    id: diagnosticIcon
                                    anchors.fill: parent
                                    source: "qrc:/ico/diagnostic.svg"
                                    sourceSize: Qt.size(14, 14)
                                    fillMode: Image.PreserveAspectFit
                                    visible: false
                                }
                                ColorOverlay {
                                    anchors.fill: diagnosticIcon
                                    source: diagnosticIcon
                                    color: T.Theme.textPrimary
                                }
                            }

                            Text {
                                text: "适配诊断"
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                renderType: Text.QtRendering
                            }
                        }

                        Text {
                            id: diagnosticSubtitle
                            Layout.fillWidth: true
                            text: deviceDialog.diagnosticBusy
                                  ? "正在采集设备识别与协议数据，请保持设备连接…"
                                  : deviceDialog.diagnosticMessage !== ""
                                    ? deviceDialog.diagnosticMessage
                                    : "导出该设备的识别与协议读取记录，用于适配分析"
                            color: deviceDialog.diagnosticMessage !== "" && !deviceDialog.diagnosticOk
                                   ? T.Theme.danger : T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            wrapMode: deviceDialog.diagnosticOk && deviceDialog.diagnosticMessage !== ""
                                      ? Text.NoWrap : Text.Wrap
                            maximumLineCount: deviceDialog.diagnosticOk
                                              && deviceDialog.diagnosticMessage !== "" ? 1 : 2
                            elide: deviceDialog.diagnosticOk && deviceDialog.diagnosticMessage !== ""
                                   ? Text.ElideMiddle : Text.ElideRight
                            renderType: Text.QtRendering

                            MouseArea {
                                id: diagnosticSubtitleHover
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.NoButton
                            }

                            ToolTip {
                                visible: diagnosticSubtitleHover.containsMouse
                                         && deviceDialog.diagnosticMessage !== ""
                                delay: 400
                                text: deviceDialog.diagnosticMessage
                            }
                        }
                    }

                    C.AppButton {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: 112
                        text: deviceDialog.diagnosticBusy
                              ? "采集中…"
                              : deviceDialog.diagnosticOk
                                ? "打开文件目录"
                                : "导出诊断数据"
                        enabled: !deviceDialog.diagnosticBusy
                        onClicked: {
                            if (deviceDialog.diagnosticOk) {
                                BatteryHelper.openDiagnosticsFolder()
                                return
                            }
                            root.clearNameFocus()
                            deviceDialog.diagnosticBusy = true
                            deviceDialog.diagnosticOk = false
                            deviceDialog.diagnosticMessage = ""
                            BatteryHelper.exportDiagnostic(root.currentDeviceId)
                        }
                    }
                }

                Connections {
                    target: BatteryHelper
                    function onDiagnosticExported(ok, filePath, message) {
                        deviceDialog.diagnosticBusy = false
                        deviceDialog.diagnosticOk = ok
                        deviceDialog.diagnosticMessage = ok ? filePath : message
                    }
                }
            }
        }
    }
}
