import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 热键页面：为各工具的热键设置快捷键（iOS 分组卡片风格）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    // 仅保留配置了热键的工具，避免无热键的工具出现空分组标题
    function hotkeyToolIds() {
        var ids = []
        var all = ToolManager.toolIds()
        for (var i = 0; i < all.length; ++i) {
            if (ToolManager.toolHotkeyNames(all[i]).length > 0)
                ids.push(all[i])
        }
        return ids
    }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        Repeater {
            model: hotkeyToolIds()

            delegate: ColumnLayout {
                id: toolGroup
                width: parent.width
                spacing: T.Theme.marginMedium

                // 保存当前工具 ID，供内层引用
                property string toolId: modelData

                Text {
                    text: ToolManager.toolName(toolGroup.toolId)
                    font.pixelSize: T.Theme.fontSizeSmall
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    color: T.Theme.textSecondary
                    leftPadding: T.Theme.marginLarge
                    topPadding: index === 0 ? T.Theme.marginMedium : 0
                }

                C.GroupBox {
                    Layout.fillWidth: true
                    Layout.leftMargin: T.Theme.marginMedium
                    Layout.rightMargin: T.Theme.marginMedium

                    ColumnLayout {
                        width: parent.width
                        spacing: 0

                        Repeater {
                            model: ToolManager.toolHotkeyNames(toolGroup.toolId)

                            delegate: ColumnLayout {
                                width: parent.width
                                spacing: 0

                                // 当前热键名
                                property string hotkeyName: modelData

                                C.SettingsRow {
                                    title: hotkeyName
                                    subtitle: toolHotkeyDescription(hotkeyName)
                                    C.HotkeyField {
                                        id: hotkeyField
                                        sequence: Settings.loadConfig("hotkey:" + toolGroup.toolId + ":" + hotkeyName)
                                        Component.onCompleted: {
                                            // 程序启动时读取数据库配置的注册结果，冲突则提示
                                            var key = "hotkey:" + toolGroup.toolId + ":" + hotkeyName
                                            if (Settings.isHotkeyConflict(key)) {
                                                hotkeyField.alert = true
                                                hotkeyField.alertText = "热键冲突，已被占用"
                                            }
                                        }
                                        onSequenceCommitted: {
                                            var key = "hotkey:" + toolGroup.toolId + ":" + hotkeyName
                                            var seq = hotkeyField.sequence
                                            Settings.unregisterHotkey(key)
                                            Settings.saveConfig(key, "")
                                            hotkeyField.alert = false
                                            hotkeyField.alertText = ""
                                            if (seq !== "") {
                                                if (!Settings.registerHotkey(key, seq)) {
                                                    hotkeyField.alert = true
                                                    hotkeyField.alertText = "热键冲突，已被占用"
                                                }
                                            }
                                            Settings.saveConfig(key, seq)
                                        }
                                    }
                                }

                                C.Separator {
                                    Layout.fillWidth: true
                                    visible: index < hotkeyCount() - 1
                                }
                            }
                        }
                    }
                }

                function hotkeyCount() { return ToolManager.toolHotkeyNames(toolGroup.toolId).length }
                function toolHotkeyDescription(name) {
                    var names = ToolManager.toolHotkeyNames(toolGroup.toolId)
                    var descs = ToolManager.toolHotkeyDescriptions(toolGroup.toolId)
                    var i = names.indexOf(name)
                    return i >= 0 ? descs[i] : ""
                }
            }
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }
}
