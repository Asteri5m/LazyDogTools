import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 主题和颜色页面：配色方案 + 字体和大小
C.SpringScrollView {
    id: scroll
    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // ===== 主题和颜色 =====
        Text {
            text: "主题和颜色"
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

                // 主题模式
                C.SettingsRow {
                    iconSource: "qrc:/ico/contrast-line.svg"
                    title: "主题"
                    C.SegmentedControl {
                        id: modeSegment
                        options: ["跟随系统", "浅色", "深色"]
                        Component.onCompleted: {
                            currentIndex = Math.max(0, options.indexOf(ThemeManager.themeMode))
                        }
                        onActivated: (index) => ThemeManager.switchThemeMode(options[index])
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // 主色调（圆点选项组）
                C.SettingsRow {
                    iconSource: "qrc:/ico/palette-line.svg"
                    title: "主色调"
                    subtitle: "选中项、焦点和按钮：" + ThemeManager.themeName
                    C.ColorDotGroup {
                        id: colorDots
                        colors: ThemeManager.presetPrimaryColorList()
                        Component.onCompleted: {
                            syncToTheme()
                        }
                        onActivated: (index) => {
                            var presetNames = ThemeManager.presetNames()
                            ThemeManager.switchToPreset(presetNames[index])
                        }
                        function syncToTheme() {
                            var cur = ThemeManager.primaryColor
                            var idx = -1
                            for (var i = 0; i < colors.length; i++) {
                                if (colors[i] === cur) { idx = i; break }
                            }
                            currentIndex = idx >= 0 ? idx : 0
                        }
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // 背景色调
                C.SettingsRow {
                    iconSource: "qrc:/ico/paint-line.svg"
                    title: "背景色调"
                    C.AppComboBox {
                        id: toneCombo
                        model: ["默认", "跟随主色调"].concat(ThemeManager.presetNames().slice(1))
                        Component.onCompleted: {
                            currentIndex = Math.max(0, model.indexOf(ThemeManager.backgroundTone))
                        }
                        onActivated: ThemeManager.switchBackgroundTone(currentText)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // 背景质感
                C.SettingsRow {
                    iconSource: "qrc:/ico/brush-line.svg"
                    title: "背景质感"
                    C.AppComboBox {
                        id: textureCombo
                        model: ["默认", "Mica", "Mica Alt", "亚克力"]
                        Component.onCompleted: {
                            currentIndex = Math.max(0, model.indexOf(ThemeManager.backgroundTexture))
                        }
                        onActivated: ThemeManager.switchBackgroundTexture(currentText)
                    }
                }
            }
        }

        // ===== 字体和大小 =====
        Text {
            text: "字体和大小"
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

                // 字体
                C.SettingsRow {
                    iconSource: "qrc:/ico/font-family.svg"
                    title: "字体"
                    C.AppComboBox {
                        id: fontCombo
                        model: ThemeManager.fontFamilies()
                        Component.onCompleted: {
                            currentIndex = Math.max(0, model.indexOf(ThemeManager.fontFamily))
                        }
                        onActivated: ThemeManager.switchFontFamily(currentText)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // freetype 字体引擎
                C.SettingsRow {
                    iconSource: "qrc:/ico/text.svg"
                    title: "启动 freetype 字体引擎"
                    subtitle: "统一字体渲染效果，适应不同设备（重启后生效）"
                    C.AppSwitch {
                        id: freetypeSwitch
                        checked: ThemeManager.freetypeEnabled
                        onToggled: ThemeManager.switchFreetypeEnabled(checked)
                    }
                }

                C.Separator { Layout.fillWidth: true }

                // 字体大小
                C.SettingsRow {
                    iconSource: "qrc:/ico/font-size.svg"
                    title: "字体大小"
                    C.SegmentedControl {
                        id: fontSizeSegment
                        options: ["小", "中", "大"]
                        Component.onCompleted: {
                            currentIndex = Math.max(0, options.indexOf(ThemeManager.fontSize))
                        }
                        onActivated: (index) => ThemeManager.switchFontSize(options[index])
                    }
                }
            }
        }

        // ===== 恢复默认 =====
        C.GroupBox {
            Layout.fillWidth: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium

            C.SettingsRow {
                iconSource: "qrc:/ico/arrow-go-back-line.svg"
                title: "恢复默认外观"
                C.AppButton {
                    primary: false
                    text: "恢复默认"
                    onClicked: resetToDefault()
                }
            }
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }

    // 恢复默认外观：同步 ThemeManager 与各控件状态
    function resetToDefault() {
        ThemeManager.switchToPreset("默认")
        ThemeManager.switchThemeMode("跟随系统")
        ThemeManager.switchBackgroundTone("默认")
        ThemeManager.switchBackgroundTexture("默认")
        ThemeManager.switchFontFamily("MiSans")
        ThemeManager.switchFontSize("中")
        ThemeManager.switchFreetypeEnabled(true)

        // 同步控件显示状态
        modeSegment.currentIndex = Math.max(0, modeSegment.options.indexOf("跟随系统"))
        colorDots.syncToTheme()
        toneCombo.currentIndex = Math.max(0, toneCombo.model.indexOf("默认"))
        textureCombo.currentIndex = Math.max(0, textureCombo.model.indexOf("默认"))
        fontCombo.currentIndex = Math.max(0, fontCombo.model.indexOf("MiSans"))
        freetypeSwitch.checked = true
        fontSizeSegment.currentIndex = Math.max(0, fontSizeSegment.options.indexOf("中"))
    }
}
