import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 音频助手偏好页（iOS 分组卡片风格）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // ===== 模式 =====
        Text {
            text: "模式"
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

            C.SettingsRow {
                iconSource: "qrc:/ico/cpu-line.svg"
                title: "触发任务算法"
                subtitle: "选择触发任务的算法模式"
                C.AppComboBox {
                    id: modeCombo
                    model: ["进程模式", "窗口模式", "智能模式"]
                    Component.onCompleted: {
                        currentIndex = Math.max(0, model.indexOf(AudioHelper.queryConfig("任务模式")))
                    }
                    onActivated: AudioHelper.setConfig("任务模式", currentText)
                }
            }
        }

        // ===== 场景 =====
        Text {
            text: "场景"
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

            C.SettingsRow {
                iconSource: "qrc:/ico/focus-3-line.svg"
                title: "场景识别"
                subtitle: "多条关联规则命中时的场景选择"
                C.AppComboBox {
                    id: sceneCombo
                    model: ["游戏场景", "影音场景", "普通场景"]
                    Component.onCompleted: {
                        currentIndex = Math.max(0, model.indexOf(AudioHelper.queryConfig("场景识别")))
                    }
                    onActivated: AudioHelper.setConfig("场景识别", currentText)
                }
            }
        }

        // ===== 通知 =====
        Text {
            text: "通知"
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

            C.SettingsRow {
                iconSource: "qrc:/ico/notification-3-line.svg"
                title: "切换时通知"
                C.AppSwitch {
                    id: notifySwitch
                    checked: AudioHelper.queryConfig("切换时通知") === "true"
                    onToggled: AudioHelper.setConfig("切换时通知", checked ? "true" : "false")
                }
            }
        }

        // ===== 过滤 =====
        Text {
            text: "过滤"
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
                    iconSource: "qrc:/ico/filter-3-line.svg"
                    title: "过滤系统项"
                    subtitle: "添加关联项时过滤系统应用的进程与窗口"
                    C.AppSwitch {
                        id: filterProcessSwitch
                        checked: AudioHelper.queryConfig("过滤系统项") === "true"
                        onToggled: AudioHelper.setConfig("过滤系统项", checked ? "true" : "false")
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/file-copy-line.svg"
                    title: "过滤重复项"
                    subtitle: "添加关联项时过滤同一可执行文件的重复进程"
                    C.AppSwitch {
                        id: filterRepetitionSwitch
                        checked: AudioHelper.queryConfig("过滤重复项") === "true"
                        onToggled: AudioHelper.setConfig("过滤重复项", checked ? "true" : "false")
                    }
                }
            }
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }
}
