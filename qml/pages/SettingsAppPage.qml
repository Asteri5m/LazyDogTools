import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 应用页面：工具启用/禁用与跳转（iOS 分组卡片风格）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        Text {
            text: "应用"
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

                Repeater {
                    model: ToolManager.toolIds()

                    delegate: ColumnLayout {
                        width: parent.width
                        spacing: 0

                        C.SettingsRow {
                            leadingIconSource: toolIconSource(modelData)
                            title: ToolManager.toolName(modelData)
                            subtitle: ToolManager.toolDescription(modelData)

                            C.AppSwitch {
                                id: toolSwitch
                                checked: Settings.loadConfig("enable:" + ToolManager.toolName(modelData)) === "true"
                                onToggled: {
                                    // 先切换工具运行状态（热键注册依赖启停状态），再持久化配置
                                    if (checked)
                                        ToolManager.enableTool(modelData)
                                    else
                                        ToolManager.disableTool(modelData)
                                    Settings.saveConfig("enable:" + ToolManager.toolName(modelData), checked ? "true" : "false")
                                }
                            }
                            C.AppButton {
                                primary: true
                                text: "打开"
                                enabled: toolSwitch.checked
                                onClicked: ToolManager.showTool(modelData)
                            }
                        }

                        C.Separator {
                            Layout.fillWidth: true
                            visible: index < toolCount() - 1
                        }
                    }
                }
            }
        }

        // 说明
        Text {
            text: "启用工具后，可通过托盘菜单或跳转按钮打开对应窗口"
            font.pixelSize: T.Theme.fontSizeSmall
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            color: T.Theme.textSecondary
            leftPadding: T.Theme.marginLarge
            rightPadding: T.Theme.marginLarge
            wrapMode: Text.Wrap
            Layout.fillWidth: true
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }

    function toolCount() { return ToolManager.toolIds().length }

    // 工具图标路径转为 qrc URL（ToolManager 返回 ":/ico/..." 形式）
    function toolIconSource(toolId) {
        var path = ToolManager.toolIcon(toolId) || ""
        if (path.indexOf(":/") === 0)
            return "qrc" + path
        return path
    }
}
