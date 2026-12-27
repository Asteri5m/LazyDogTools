import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 单词助手偏好页：大模型 API、学习资料与弹窗复习
C.SpringScrollView {
    id: scroll

    // 常见服务商的 OpenAI 兼容地址；模型名称变化较快，由用户获取或填写
    readonly property var providers: [
        { name: "自定义", url: "" },
        { name: "DeepSeek", url: "https://api.deepseek.com/v1" },
        { name: "通义千问", url: "https://dashscope.aliyuncs.com/compatible-mode/v1" },
        { name: "Kimi", url: "https://api.moonshot.cn/v1" },
        { name: "OpenAI", url: "https://api.openai.com/v1" }
    ]
    property string apiMessage: ""
    property bool apiOk: false
    property bool testing: false
    property bool fetching: false
    property var modelOptions: []
    property string popupPosition: WordHelper.queryConfig("弹窗位置")

    function providerIndex(url) {
        for (var i = 1; i < providers.length; i++) {
            if (providers[i].url === url)
                return i
        }
        return 0
    }

    // 输入框失去焦点前直接点按钮时，先保存尚未提交的内容
    function commitApi() {
        WordHelper.setConfig("API地址", urlField.text.trim())
        if (keyField.text.trim() !== "") {
            if (WordHelper.setApiKey(keyField.text))
                keyField.clear()
        }
        WordHelper.setConfig("模型", modelField.text.trim())
    }

    Connections {
        target: WordHelper
        function onConnectionTested(ok, message) {
            scroll.testing = false
            scroll.apiOk = ok
            scroll.apiMessage = message
        }
        function onConfigChanged(key, value) {
            if (key === "弹窗位置")
                scroll.popupPosition = value
        }
        function onModelsFetched(models, error) {
            scroll.fetching = false
            scroll.modelOptions = models
            scroll.apiOk = error === ""
            scroll.apiMessage = error === "" ? "共 " + models.length + " 个模型，请在下拉框中选择" : error
        }
    }

    component SectionTitle: Text {
        font.pixelSize: T.Theme.fontSizeSmall
        font.family: T.Theme.fontPrimary
        font.weight: T.Theme.fontWeightRegular
        color: T.Theme.textSecondary
        leftPadding: T.Theme.marginLarge
    }

    component Card: C.GroupBox {
        Layout.fillWidth: true
        Layout.leftMargin: T.Theme.marginMedium
        Layout.rightMargin: T.Theme.marginMedium
    }

    component ConfigCombo: C.AppComboBox {
        property var options: []
        Layout.preferredWidth: 160
        model: options
        Component.onCompleted: currentIndex = Math.max(0, options.indexOf(WordHelper.queryConfig(configKey)))
        onActivated: WordHelper.setConfig(configKey, currentText)
    }

    component ConfigSwitch: C.AppSwitch {
        checked: WordHelper.queryConfig(configKey) === "true"
        onToggled: WordHelper.setConfig(configKey, checked ? "true" : "false")
    }

    component ConfigField: C.AppTextField {
        property string configKey: ""
        Layout.preferredWidth: 280
        Component.onCompleted: text = WordHelper.queryConfig(configKey)
        onEditingFinished: WordHelper.setConfig(configKey, text.trim())
    }

    ColumnLayout {
        width: scroll.availableWidth
        spacing: T.Theme.marginMedium

        // ===== 大模型 =====
        SectionTitle {
            text: "大模型 API（兼容 OpenAI 格式）"
            topPadding: T.Theme.marginMedium
        }

        Card {
            C.SettingsRow {
                Layout.fillWidth: true
                title: "服务商"
                C.AppComboBox {
                    id: providerCombo
                    Layout.preferredWidth: 160
                    model: scroll.providers.map(function(item) { return item.name })
                    currentIndex: scroll.providerIndex(urlField.text.trim())
                    onActivated: (index) => {
                        if (index > 0) {
                            urlField.text = scroll.providers[index].url
                            WordHelper.setConfig("API地址", urlField.text)
                        }
                        // 用户操作会打断绑定，重新绑定以便跟随地址变化
                        currentIndex = Qt.binding(function() {
                            return scroll.providerIndex(urlField.text.trim())
                        })
                    }
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "API 地址"
                subtitle: "更换服务商后需重新填写密钥"
                ConfigField {
                    id: urlField
                    configKey: "API地址"
                    placeholderText: "https://"
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "API 密钥"
                subtitle: WordHelper.hasApiKey ? "已加密保存在本机" : "加密后仅保存在本机"
                C.AppTextField {
                    id: keyField
                    Layout.preferredWidth: WordHelper.hasApiKey ? 216 : 280
                    echoMode: TextInput.Password
                    placeholderText: WordHelper.hasApiKey ? "已设置，输入可替换" : "粘贴密钥，按回车保存"
                    onEditingFinished: {
                        if (text.trim() !== "" && WordHelper.setApiKey(text))
                            clear()
                    }
                }
                C.AppButton {
                    visible: WordHelper.hasApiKey
                    text: "清除"
                    onClicked: WordHelper.setApiKey("")
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "模型"
                ConfigField {
                    id: modelField
                    visible: scroll.modelOptions.length === 0
                    Layout.preferredWidth: 188
                    configKey: "模型"
                    placeholderText: "填写模型名称"
                }
                C.AppComboBox {
                    visible: scroll.modelOptions.length > 0
                    Layout.preferredWidth: 188
                    model: scroll.modelOptions
                    onModelChanged: currentIndex = scroll.modelOptions.indexOf(modelField.text)
                    displayText: currentIndex >= 0 ? currentText : "请选择"
                    onActivated: {
                        modelField.text = currentText
                        WordHelper.setConfig("模型", currentText)
                    }
                }
                C.AppButton {
                    enabled: !scroll.fetching
                    text: scroll.modelOptions.length > 0 ? "手动填写" : (scroll.fetching ? "获取中…" : "获取列表")
                    onClicked: {
                        scroll.apiMessage = ""
                        if (scroll.modelOptions.length > 0) {
                            scroll.modelOptions = []
                            return
                        }
                        scroll.commitApi()
                        scroll.fetching = true
                        WordHelper.fetchModels()
                    }
                }
            }
            C.Separator { Layout.fillWidth: true }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: T.Theme.marginMedium
                Layout.leftMargin: T.Theme.marginLarge
                Layout.rightMargin: T.Theme.marginLarge
                Text {
                    Layout.fillWidth: true
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    text: scroll.apiMessage !== "" ? scroll.apiMessage
                                                   : "查询内容和学习资料会发送给所填的服务商，费用由其收取"
                    color: scroll.apiMessage === "" ? T.Theme.textTertiary
                         : scroll.apiOk ? T.Theme.accent : T.Theme.danger
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                }
                C.AppButton {
                    primary: true
                    enabled: !scroll.testing
                    text: scroll.testing ? "测试中…" : "测试连接"
                    onClicked: {
                        scroll.commitApi()
                        scroll.apiMessage = ""
                        scroll.testing = true
                        WordHelper.testConnection()
                    }
                }
            }
        }

        // ===== 学习资料 =====
        SectionTitle { text: "关于我（用于生成更贴近你的例句）" }

        Card {
            C.SettingsRow {
                Layout.fillWidth: true
                title: "英语水平"
                ConfigCombo {
                    configKey: "英语水平"
                    options: ["初中", "高中", "四级", "六级", "考研", "雅思/托福", "专业"]
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "职业"
                ConfigField {
                    configKey: "职业"
                    maximumLength: 50
                    placeholderText: "例如：设计师"
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "兴趣"
                ConfigField {
                    configKey: "兴趣"
                    maximumLength: 100
                    placeholderText: "例如：游戏、摄影、旅行"
                }
            }
        }

        // ===== 划词翻译 =====
        SectionTitle { text: "划词翻译" }

        Card {
            C.SettingsRow {
                Layout.fillWidth: true
                title: "选中文字后显示“查询”"
                subtitle: "点击查询后，选中的文字才会发送给上面填写的服务商"
                ConfigSwitch { configKey: "划词翻译" }
            }
        }

        // ===== 弹窗复习 =====
        SectionTitle { text: "弹窗复习" }

        Card {
            C.SettingsRow {
                Layout.fillWidth: true
                title: "不定时弹出复习"
                subtitle: "今天已弹出 " + WordHelper.todayCount + " 次；全屏或离开电脑时不会弹出"
                ConfigSwitch { configKey: "弹窗复习" }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "今天暂停"
                subtitle: "明天自动恢复"
                C.AppSwitch {
                    checked: WordHelper.pausedToday
                    onToggled: {
                        WordHelper.setPausedToday(checked)
                        checked = Qt.binding(function() { return WordHelper.pausedToday })
                    }
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "弹出间隔"
                ConfigCombo {
                    configKey: "弹出间隔"
                    options: ["5～10 分钟", "10～20 分钟", "20～40 分钟", "40～60 分钟", "60～120 分钟"]
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "每日上限"
                ConfigCombo {
                    configKey: "每日上限"
                    options: ["5 次", "10 次", "15 次", "20 次", "30 次", "不限"]
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "弹窗位置"
                subtitle: scroll.popupPosition === "自定义" ? "弹出后可用鼠标拖动，下次在同一位置弹出" : ""
                C.AppButton {
                    visible: scroll.popupPosition === "自定义"
                    text: "回到右下角"
                    onClicked: {
                        WordHelper.setConfig("弹窗X", "")
                        WordHelper.setConfig("弹窗Y", "")
                    }
                }
                ConfigCombo {
                    configKey: "弹窗位置"
                    options: ["右下", "右上", "左下", "左上", "自定义"]
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "停留时间"
                subtitle: "鼠标停在弹窗上时不会消失"
                ConfigCombo {
                    configKey: "停留时间"
                    options: ["10 秒", "15 秒", "30 秒", "60 秒", "不自动关闭"]
                }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "弹出时自动发音"
                ConfigSwitch { configKey: "弹出时发音" }
            }
            C.Separator { Layout.fillWidth: true }
            C.SettingsRow {
                Layout.fillWidth: true
                title: "预览效果"
                subtitle: "从单词本里取一条立即弹出，不计入次数"
                C.AppButton {
                    text: "弹出一次"
                    onClicked: WordHelper.reviewNow()
                }
            }
        }

        Item { Layout.preferredHeight: T.Theme.marginLarge }
    }
}
