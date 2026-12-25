import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 基础设置页：启动、更新、日志（iOS 分组卡片风格）
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // ===== 启动 =====
        Text {
            text: "启动"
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
                    iconSource: "qrc:/ico/restart-line.svg"
                    title: "开机自启动"
                    C.AppSwitch {
                        id: startSwitch
                        checked: Settings.loadConfig("开机自启动") === "true"
                        onToggled: {
                            if (!Settings.setApplicationStartup(checked))
                                checked = !checked
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/shield-user-line.svg"
                    title: "管理员模式启动"
                    C.AppSwitch {
                        id: adminSwitch
                        checked: Settings.loadConfig("管理员模式启动") === "true"
                        onToggled: Settings.saveConfig("管理员模式启动", checked ? "true" : "false")
                    }
                }
            }
        }

        // ===== 更新 =====
        Text {
            text: "更新"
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
                    iconSource: "qrc:/ico/refresh-line.svg"
                    title: "自动检查更新"
                    C.AppSwitch {
                        id: updateSwitch
                        checked: Settings.loadConfig("自动更新") === "true"
                        onToggled: {
                            Settings.saveConfig("自动更新", checked ? "true" : "false")
                            Settings.applyUpdateTimer()
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/download-cloud-line.svg"
                    title: "自动下载更新"
                    subtitle: "检测到新版本后自动静默下载"
                    C.AppSwitch {
                        id: autoDownloadSwitch
                        checked: Settings.loadConfig("自动下载") === "true"
                        onToggled: Settings.saveConfig("自动下载", checked ? "true" : "false")
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/timer-line.svg"
                    title: "检测间隔"
                    C.AppComboBox {
                        id: intervalCombo
                        model: ["仅启动时检测", "1小时", "2小时", "6小时", "12小时", "1天", "2天", "3天", "1周", "1月"]
                        Component.onCompleted: {
                            currentIndex = intervalToIndex(Settings.loadConfig("检测间隔"))
                        }
                        onActivated: {
                            Settings.saveConfig("检测间隔", intervalToHours(currentIndex))
                            Settings.applyUpdateTimer()
                        }
                    }
                }
            }
        }

        // ===== 更新状态 =====
        Text {
            text: "版本"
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
                    iconSource: "qrc:/ico/install-line.svg"
                    title: updateTitle()
                    subtitle: updateHint()
                    C.AppButton {
                        primary: true
                        text: updateButtonText()
                        enabled: Settings.updateState !== 2
                        onClicked: {
                            switch (Settings.updateState) {
                            case 0: Settings.checkForUpdates(); break
                            case 1: Settings.downloadLatestUpdate(); break
                            case 3: Settings.installReadyUpdate(); break
                            }
                        }
                    }
                }

                // 下载进度条（仅下载中显示，不提供取消）
                Rectangle {
                    visible: Settings.updateState === 2
                    Layout.fillWidth: true
                    Layout.leftMargin: T.Theme.marginLarge
                    Layout.rightMargin: T.Theme.marginLarge
                    Layout.bottomMargin: T.Theme.marginMedium
                    Layout.preferredHeight: 4
                    radius: 2
                    color: T.Theme.fillTertiary

                    Rectangle {
                        height: parent.height
                        width: Math.max(0, Math.min(1, Settings.updateProgress)) * parent.width
                        radius: 2
                        color: T.Theme.accent
                        Behavior on width { NumberAnimation { duration: 100; easing.type: Easing.OutQuad } }
                    }
                }
            }
        }

        // ===== 日志 =====
        Text {
            text: "日志"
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
                    iconSource: "qrc:/ico/file-text-line.svg"
                    title: "日志等级"
                    subtitle: "低于所选等级的日志不记录"
                    C.AppComboBox {
                        id: levelCombo
                        model: ["调试", "信息", "警告", "错误", "致命"]
                        Component.onCompleted: {
                            var idx = model.indexOf(Settings.loadConfig("日志等级"))
                            currentIndex = idx >= 0 ? idx : 1
                        }
                        onActivated: Settings.saveConfig("日志等级", currentText)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/loop-left-line.svg"
                    title: "轮转方式"
                    C.SegmentedControl {
                        id: modeSegment
                        options: ["日期", "大小"]
                        Component.onCompleted: {
                            currentIndex = Math.max(0, options.indexOf(Settings.loadConfig("日志轮转方式")))
                        }
                        onActivated: (index) => {
                            Settings.saveConfig("日志轮转方式", options[index])
                            sizeCombo.enabled = options[index] === "大小"
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/file-zip-line.svg"
                    title: "轮转大小"
                    subtitle: "达到该大小后自动轮转"
                    C.AppComboBox {
                        id: sizeCombo
                        model: ["1 MB", "2 MB", "5 MB", "10 MB"]
                        enabled: modeSegment.options[modeSegment.currentIndex] === "大小"
                        Component.onCompleted: {
                            var idx = model.indexOf(Settings.loadConfig("日志轮转大小") + " MB")
                            currentIndex = idx >= 0 ? idx : 2
                        }
                        onActivated: Settings.saveConfig("日志轮转大小", currentText.replace(" MB", ""))
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/file-list-3-line.svg"
                    title: "轮转数量"
                    subtitle: "最多保留的日志文件数量"
                    C.AppComboBox {
                        id: countCombo
                        model: ["10", "20", "30", "50", "100"]
                        Component.onCompleted: {
                            var idx = model.indexOf(Settings.loadConfig("日志轮转数量"))
                            currentIndex = idx >= 0 ? idx : 2
                        }
                        onActivated: Settings.saveConfig("日志轮转数量", currentText)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                C.SettingsRow {
                    iconSource: "qrc:/ico/folder-open-line.svg"
                    title: "日志存储路径"
                    subtitle: Settings.logDirPath()
                    C.AppButton {
                        primary: false
                        text: "查看日志"
                        onClicked: Qt.openUrlExternally("file:///" + Settings.logDirPath() + "/log.txt")
                    }
                }
            }
        }

        // 底部留白
        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }

    // ===== 更新状态联动 =====
    function updateTitle() {
        switch (Settings.updateState) {
        case 0: return "检查更新"
        case 1: return "下载更新"
        case 2: return "正在下载更新"
        case 3: return "安装更新"
        default: return "检查更新"
        }
    }
    function updateHint() {
        switch (Settings.updateState) {
        case 0: return "当前版本 " + Settings.currentVersion
        case 1: return "检测到 v" + Settings.updateVersion + " 版本可用"
        case 2: {
            var pct = Math.round(Math.max(0, Math.min(1, Settings.updateProgress)) * 100)
            var text = pct + "%"
            if (Settings.updateTotalSize > 0) {
                text += " · " + formatSize(Settings.updateDownloaded)
                        + " / " + formatSize(Settings.updateTotalSize)
            }
            if (Settings.updateSourceName !== "")
                text += " · 来源：" + Settings.updateSourceName
            return text
        }
        case 3: return "v" + Settings.updateVersion + " 已下载就绪"
        default: return "当前版本 " + Settings.currentVersion
        }
    }
    function formatSize(bytes) {
        if (!bytes || bytes <= 0)
            return "0 B"
        if (bytes < 1024)
            return bytes + " B"
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB"
        return (bytes / (1024 * 1024)).toFixed(1) + " MB"
    }
    function updateButtonText() {
        switch (Settings.updateState) {
        case 0: return "检查更新"
        case 1: return "立即下载"
        case 2: return "下载中"
        case 3: return "立即安装"
        default: return "检查更新"
        }
    }

    // 检测间隔：小时数 -> 下拉框索引
    function intervalToIndex(hours) {
        switch (parseInt(hours)) {
        case 0:   return 0   // 仅启动时检测
        case 1:   return 1   // 1小时
        case 2:   return 2   // 2小时
        case 6:   return 3   // 6小时
        case 12:  return 4   // 12小时
        case 24:  return 5   // 1天
        case 48:  return 6   // 2天
        case 72:  return 7   // 3天
        case 168: return 8   // 1周
        case 720: return 9   // 1月
        default:  return 0
        }
    }

    // 检测间隔：下拉框索引 -> 小时数
    function intervalToHours(index) {
        switch (index) {
        case 0: return 0     // 仅启动时检测
        case 1: return 1     // 1小时
        case 2: return 2     // 2小时
        case 3: return 6     // 6小时
        case 4: return 12    // 12小时
        case 5: return 24    // 1天
        case 6: return 48    // 2天
        case 7: return 72    // 3天
        case 8: return 168   // 1周
        case 9: return 720   // 1月
        default: return 0
        }
    }
}
