import QtQuick
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T

// 单词助手学习卡片：单词显示音标、释义、搭配、例句；句子显示翻译、重点词和讲解
GroupBox {
    id: root

    property var card: ({})
    readonly property bool isWord: card.kind === "word"
    // 点击重点词时请求查询
    signal wordClicked(string word)

    // 大模型内容一律按纯文本显示，避免被当作富文本解析
    component Label: Text {
        Layout.fillWidth: true
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: T.Theme.textPrimary
        font.family: T.Theme.fontPrimary
        font.pixelSize: T.Theme.fontSizeMedium
        font.weight: T.Theme.fontWeightRegular
    }

    component SectionTitle: Label {
        Layout.topMargin: T.Theme.marginMedium
        color: T.Theme.textSecondary
        font.pixelSize: T.Theme.fontSizeSmall
    }

    component SpeakButton: IconButton {
        property string content: ""
        implicitWidth: 28
        implicitHeight: 28
        iconSize: 16
        iconSource: "qrc:/ico/speaker.svg"
        iconColor: T.Theme.accent
        onClicked: WordHelper.speak(content)
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.margins: T.Theme.marginLarge
        spacing: 6

        // 标题
        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Label {
                text: root.card.text || ""
                font.pixelSize: root.isWord ? T.Theme.fontSizeXXLarge : T.Theme.fontSizeLarge
                font.weight: T.Theme.fontWeightSemibold
            }
            SpeakButton {
                Layout.alignment: Qt.AlignTop
                content: root.card.text || ""
            }
        }

        Label {
            visible: text !== ""
            text: root.card.phonetic || ""
            // 默认字体的重音符号会叠到字母上，音标固定使用系统字体
            font.family: "Segoe UI"
            color: T.Theme.textSecondary
        }

        // 释义
        Repeater {
            model: root.card.meanings || []
            delegate: RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Label {
                    Layout.fillWidth: false
                    Layout.alignment: Qt.AlignTop
                    visible: text !== ""
                    text: modelData.pos || ""
                    color: T.Theme.accent
                    font.weight: T.Theme.fontWeightMedium
                }
                Label { text: modelData.zh || "" }
            }
        }

        // 句子翻译
        Label {
            visible: text !== ""
            text: root.card.translation || ""
        }

        // 重点词
        SectionTitle {
            visible: (root.card.keywords || []).length > 0
            text: "重点词（点击可查询）"
        }
        Repeater {
            model: root.card.keywords || []
            delegate: RowLayout {
                Layout.fillWidth: true
                spacing: 8
                HoverHandler {
                    id: keywordHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler { onTapped: root.wordClicked(modelData.word || "") }
                Label {
                    Layout.fillWidth: false
                    Layout.alignment: Qt.AlignTop
                    text: modelData.word || ""
                    color: keywordHover.hovered ? T.Theme.accent : T.Theme.textPrimary
                }
                Label {
                    Layout.fillWidth: false
                    Layout.alignment: Qt.AlignTop
                    visible: text !== ""
                    text: modelData.phonetic || ""
                    font.family: "Segoe UI"
                    color: T.Theme.textSecondary
                }
                Label { text: modelData.zh || "" }
            }
        }

        // 搭配
        SectionTitle {
            visible: (root.card.collocations || []).length > 0
            text: "常用搭配"
        }
        Repeater {
            model: root.card.collocations || []
            delegate: Label { text: (modelData.en || "") + "　" + (modelData.zh || "") }
        }

        // 例句
        SectionTitle {
            visible: (root.card.examples || []).length > 0
            text: "例句"
        }
        Repeater {
            model: root.card.examples || []
            delegate: RowLayout {
                Layout.fillWidth: true
                spacing: 6
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: modelData.en || "" }
                    Label {
                        text: modelData.zh || ""
                        color: T.Theme.textSecondary
                    }
                }
                SpeakButton {
                    Layout.alignment: Qt.AlignTop
                    content: modelData.en || ""
                }
            }
        }

        // 提示 / 讲解
        SectionTitle {
            visible: tipLabel.visible
            text: root.isWord ? "小提示" : "讲解"
        }
        Label {
            id: tipLabel
            visible: text !== ""
            text: (root.isWord ? root.card.tip : root.card.notes) || ""
        }
    }
}
