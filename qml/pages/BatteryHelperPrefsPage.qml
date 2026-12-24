import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 电量助手偏好页（iOS 分组卡片风格）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    // 绑定偏好配置的下拉框：自动读取配置并在配置变化时刷新
    component ConfigCombo: C.AppComboBox {
        id: combo

        property var options: []
        property string fallback: ""

        model: options

        function reload() {
            var value = BatteryHelper.queryConfig(configKey)
            if (!value || value === "")
                value = fallback
            var idx = options.indexOf(value)
            currentIndex = idx >= 0 ? idx : 0
        }

        Component.onCompleted: reload()
        onActivated: BatteryHelper.setConfig(configKey, currentText)
    }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // ===== 显示 =====
        Text {
            text: "显示"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            leftPadding: T.Theme.marginLarge
            topPadding: T.Theme.marginMedium
        }

        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            ColumnLayout {
                width: parent.width
                spacing: 0

                C.SettingsRow {
                    iconSource: "qrc:/ico/pushpin-line.svg"
                    title: "托盘图标"
                    C.AppSwitch {
                        id: traySwitch
                        checked: BatteryHelper.queryConfig("托盘图标") === "true"
                        onToggled: BatteryHelper.setConfig("托盘图标", checked ? "true" : "false")
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/picture-in-picture-line.svg"
                    title: "悬浮窗"
                    C.AppSwitch {
                        id: floatSwitch
                        checked: BatteryHelper.queryConfig("悬浮窗") === "true"
                        onToggled: BatteryHelper.setConfig("悬浮窗", checked ? "true" : "false")
                    }
                }
            }
        }

        // ===== 低电量提醒 =====
        Text {
            text: "低电量提醒"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            leftPadding: T.Theme.marginLarge
        }

        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            ColumnLayout {
                width: parent.width
                spacing: 0

                C.SettingsRow {
                    iconSource: "qrc:/ico/battery-low-line.svg"
                    title: "低电量提醒"
                    C.AppSwitch {
                        id: lowNotifySwitch
                        checked: BatteryHelper.queryConfig("低电量提醒") === "true"
                        onToggled: BatteryHelper.setConfig("低电量提醒", checked ? "true" : "false")
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/battery-2-line.svg"
                    title: "低电量阈值"

                    C.AppSlider {
                        id: lowThresholdSlider
                        Layout.preferredWidth: 160
                        from: 5
                        to: 50
                        stepSize: 5
                        value: {
                            var v = parseInt(BatteryHelper.queryConfig("低电量阈值"))
                            return isNaN(v) ? 20 : v
                        }
                        onMoved: {
                            // 拖动过程中不写配置，松手时统一保存，避免托盘图标频繁刷新
                            if (!pressed)
                                BatteryHelper.setConfig("低电量阈值", String(Math.round(value)))
                        }
                        onPressedChanged: {
                            if (!pressed)
                                BatteryHelper.setConfig("低电量阈值", String(Math.round(value)))
                        }
                    }

                    Text {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(lowThresholdSlider.value) + "%"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                }
            }
        }

        // ===== 托盘图标 =====
        Text {
            text: "托盘图标"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            leftPadding: T.Theme.marginLarge
        }

        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            ColumnLayout {
                width: parent.width
                spacing: 0

                C.SettingsRow {
                    iconSource: "qrc:/ico/layout-grid-line.svg"
                    title: "托盘显示方式"
                    ConfigCombo {
                        id: trayModeCombo
                        Layout.preferredWidth: 180
                        configKey: "托盘显示方式"
                        options: ["替换主程序", "独立托盘·单个", "独立托盘·多个"]
                        fallback: "独立托盘·单个"
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/battery-charge-line.svg"
                    title: "电量来源"
                    subtitle: "单一托盘时显示数据来源"

                    C.AppComboBox {
                        id: sourceCombo
                        Layout.preferredWidth: 180

                        model: []

                        function reload() {
                            var names = BatteryHelper.deviceNames()
                            var options = ["电量最低设备"]
                            for (var i = 0; i < names.length; ++i)
                                options.push(names[i])
                            model = options

                            var current = BatteryHelper.queryConfig("托盘电量来源")
                            var idx = 0
                            if (current && current !== "电量最低设备") {
                                for (var j = 0; j < names.length; ++j) {
                                    if (BatteryHelper.deviceIdByName(names[j]) === current) {
                                        idx = j + 1
                                        break
                                    }
                                }
                            }
                            currentIndex = idx
                        }

                        Component.onCompleted: reload()
                        onActivated: (index) => {
                            if (index === 0)
                                BatteryHelper.setConfig("托盘电量来源", "电量最低设备")
                            else
                                BatteryHelper.setConfig("托盘电量来源", BatteryHelper.deviceIdByName(currentText))
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/shape-line.svg"
                    title: "电量显示风格"
                    C.TrayStylePicker {
                        id: trayStylePicker
                    }
                }
            }
        }

        // ===== 悬浮窗 =====
        Text {
            text: "悬浮窗"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            leftPadding: T.Theme.marginLarge
        }

        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            ColumnLayout {
                width: parent.width
                spacing: 0

                C.SettingsRow {
                    iconSource: "qrc:/ico/map-pin-line.svg"
                    title: "位置"
                    ConfigCombo {
                        id: floatPosCombo
                        Layout.preferredWidth: 100
                        configKey: "悬浮窗位置"
                        options: ["左上", "右上", "左下", "右下", "自定义"]
                        fallback: "右上"
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/stack-line.svg"
                    title: "显示层级"
                    ConfigCombo {
                        id: floatLevelCombo
                        Layout.preferredWidth: 100
                        configKey: "悬浮窗显示层级"
                        options: ["置顶", "正常", "底层", "桌面"]
                        fallback: "置顶"
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/cursor-line.svg"
                    title: "点击穿透"
                    C.AppSwitch {
                        id: floatClickThroughSwitch
                        checked: BatteryHelper.queryConfig("悬浮窗点击穿透") === "true"
                        onToggled: BatteryHelper.setConfig("悬浮窗点击穿透", checked ? "true" : "false")
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/contrast-drop-line.svg"
                    title: "整体透明度"

                    C.AppSlider {
                        id: floatOpacitySlider
                        Layout.preferredWidth: 160
                        from: 30
                        to: 100
                        stepSize: 5
                        value: {
                            var v = parseInt(BatteryHelper.queryConfig("悬浮窗透明度"))
                            return isNaN(v) ? 100 : v
                        }
                        onMoved: BatteryHelper.setConfig("悬浮窗透明度", String(Math.round(value)))
                    }

                    Text {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(floatOpacitySlider.value) + "%"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/contrast-drop-2-line.svg"
                    title: "背景透明度"

                    C.AppSlider {
                        id: floatBgSlider
                        Layout.preferredWidth: 160
                        from: 0
                        to: 100
                        stepSize: 5
                        value: {
                            var v = parseInt(BatteryHelper.queryConfig("悬浮窗背景透明度"))
                            return isNaN(v) ? 70 : v
                        }
                        onMoved: BatteryHelper.setConfig("悬浮窗背景透明度", String(Math.round(value)))
                    }

                    Text {
                        Layout.preferredWidth: 42
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(floatBgSlider.value) + "%"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/font-family.svg"
                    title: "字体"
                    C.AppComboBox {
                        id: floatFontCombo
                        Layout.preferredWidth: 170

                        property var options: ["默认"]
                        model: options

                        function reload() {
                            var value = BatteryHelper.queryConfig("悬浮窗字体") || "默认"
                            var idx = options.indexOf(value)
                            currentIndex = idx >= 0 ? idx : 0
                        }

                        Component.onCompleted: {
                            options = BatteryHelper.availableFonts()
                            reload()
                        }
                        onActivated: BatteryHelper.setConfig("悬浮窗字体", currentText)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/font-size.svg"
                    title: "字体大小"
                    C.AppSlider {
                        id: floatFontSizeSlider
                        Layout.preferredWidth: 160
                        from: 10
                        to: 28
                        stepSize: 1
                        value: {
                            var v = parseInt(BatteryHelper.queryConfig("悬浮窗字号"))
                            return isNaN(v) ? 13 : v
                        }
                        onMoved: BatteryHelper.setConfig("悬浮窗字号", String(Math.round(value)))
                    }
                    Text {
                        Layout.preferredWidth: 34
                        horizontalAlignment: Text.AlignRight
                        text: Math.round(floatFontSizeSlider.value) + "px"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        renderType: Text.QtRendering
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/device-line.svg"
                    title: "显示哪些设备"
                    ConfigCombo {
                        id: floatDevicesCombo
                        configKey: "悬浮窗显示设备"
                        options: ["全部设备", "仅已勾选设备"]
                        fallback: "全部设备"
                    }
                }
            }
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }

    Connections {
        target: BatteryHelper

        function onDevicesChanged() {
            sourceCombo.reload()
        }

        function onConfigChanged(key, value) {
            if (key === "托盘图标") {
                traySwitch.checked = (value === "true")
            } else if (key === "悬浮窗") {
                floatSwitch.checked = (value === "true")
            } else if (key === "低电量提醒") {
                lowNotifySwitch.checked = (value === "true")
            } else if (key === "低电量阈值") {
                var threshold = parseInt(value)
                lowThresholdSlider.value = isNaN(threshold) ? 20 : threshold
            } else if (key === "托盘显示方式") {
                trayModeCombo.reload()
            } else if (key === "托盘电量来源") {
                sourceCombo.reload()
            } else if (key === "悬浮窗位置") {
                floatPosCombo.reload()
            } else if (key === "悬浮窗显示层级") {
                floatLevelCombo.reload()
            } else if (key === "悬浮窗点击穿透") {
                floatClickThroughSwitch.checked = (value === "true")
            } else if (key === "悬浮窗透明度") {
                var opacityValue = parseInt(value)
                floatOpacitySlider.value = isNaN(opacityValue) ? 100 : opacityValue
            } else if (key === "悬浮窗背景透明度") {
                var bgValue = parseInt(value)
                floatBgSlider.value = isNaN(bgValue) ? 70 : bgValue
            } else if (key === "悬浮窗字体") {
                floatFontCombo.reload()
            } else if (key === "悬浮窗字号") {
                var fontSizeValue = parseInt(value)
                floatFontSizeSlider.value = isNaN(fontSizeValue) ? 13 : fontSizeValue
            } else if (key === "悬浮窗显示设备") {
                floatDevicesCombo.reload()
            }
        }
    }
}
