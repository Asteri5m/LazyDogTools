import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 单词助手学习页：查词、学习卡片与追问
Rectangle {
    id: root
    color: T.Theme.bgSurface

    readonly property var card: WordHelper.card
    readonly property bool hasCard: !!card.text
    signal settingsRequested()

    function focusInput() {
        searchField.forceActiveFocus()
        searchField.selectAll()
    }

    function submit(text) {
        if (text.trim() === "")
            return
        searchField.text = text
        WordHelper.lookup(text)
    }

    function sendQuestion() {
        if (questionField.text.trim() === "" || WordHelper.chatBusy)
            return
        WordHelper.ask(questionField.text)
        questionField.clear()
    }

    Connections {
        target: WordHelper
        function onLookupChanged() {
            if (!WordHelper.busy)
                scroll.contentItem.contentY = 0
        }
        // 新的追问或回答出现后滚动到底部
        function onChatChanged() {
            if (WordHelper.chatMessages.length > 0)
                Qt.callLater(function() {
                    var flick = scroll.contentItem
                    flick.contentY = Math.max(0, flick.contentHeight - flick.height)
                })
        }
    }

    component Hint: Text {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: T.Theme.textSecondary
        font.family: T.Theme.fontPrimary
        font.pixelSize: T.Theme.fontSizeMedium
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // 查询栏
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: T.Theme.marginMedium
            spacing: T.Theme.marginSmall

            C.AppTextField {
                id: searchField
                Layout.fillWidth: true
                implicitHeight: 36
                maximumLength: 500
                placeholderText: "输入单词、短语或句子，按回车查询"
                onAccepted: root.submit(text)
            }
            C.AppButton {
                Layout.preferredHeight: 36
                Layout.preferredWidth: 72
                primary: !WordHelper.busy
                text: WordHelper.busy ? "取消" : "查询"
                onClicked: WordHelper.busy ? WordHelper.cancelLookup() : root.submit(searchField.text)
            }
        }

        C.SpringScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            // 页面已有底色，再叠一层会使半透明材质下的内容区与侧边栏割裂
            background: Item {}

            ColumnLayout {
                width: scroll.availableWidth
                spacing: T.Theme.marginMedium

                // 状态提示
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.margins: T.Theme.marginLarge
                    spacing: T.Theme.marginMedium
                    visible: WordHelper.busy || WordHelper.lookupError !== "" || !root.hasCard

                    BusyIndicator {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        visible: WordHelper.busy
                        running: visible
                    }
                    Hint {
                        color: !WordHelper.busy && WordHelper.lookupError !== "" ? T.Theme.danger
                                                                                 : T.Theme.textSecondary
                        text: WordHelper.busy ? "正在生成学习内容…"
                              : WordHelper.lookupError !== "" ? WordHelper.lookupError
                              : WordHelper.configured ? "查过的单词会自动加入单词本，并在之后不定时弹出来帮你复习"
                              : "先在“偏好”里填写大模型 API，就可以开始查词了"
                    }
                    C.AppButton {
                        Layout.alignment: Qt.AlignHCenter
                        visible: !WordHelper.busy && !WordHelper.configured
                        primary: true
                        text: "去设置"
                        onClicked: root.settingsRequested()
                    }
                }

                // 学习卡片
                C.WordCard {
                    Layout.fillWidth: true
                    Layout.leftMargin: T.Theme.marginMedium
                    Layout.rightMargin: T.Theme.marginMedium
                    visible: root.hasCard && !WordHelper.busy
                    card: root.card
                    onWordClicked: (word) => root.submit(word)
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: T.Theme.marginMedium
                    Layout.rightMargin: T.Theme.marginMedium
                    visible: root.hasCard && !WordHelper.busy
                    spacing: T.Theme.marginSmall

                    C.AppButton {
                        enabled: !root.card.saved
                        text: root.card.saved ? "已在单词本" : "加入单词本"
                        onClicked: WordHelper.saveCard()
                    }
                    C.AppButton {
                        visible: !!root.card.saved
                        text: root.card.mastered ? "重新学习" : "标记已掌握"
                        onClicked: WordHelper.setMastered(root.card.id, !root.card.mastered)
                    }
                    Item { Layout.fillWidth: true }
                    C.AppButton {
                        text: "重新生成"
                        onClicked: WordHelper.regenerate()
                    }
                }

                // 追问记录
                Repeater {
                    model: WordHelper.chatMessages
                    delegate: Rectangle {
                        id: bubble
                        readonly property bool mine: modelData.role === "user"
                        readonly property real maxWidth: scroll.availableWidth * 0.82
                        Layout.alignment: mine ? Qt.AlignRight : Qt.AlignLeft
                        Layout.leftMargin: T.Theme.marginMedium
                        Layout.rightMargin: T.Theme.marginMedium
                        Layout.preferredWidth: Math.min(maxWidth, bubbleMetrics.implicitWidth + 24)
                        Layout.preferredHeight: bubbleText.implicitHeight + 18
                        radius: T.Theme.radiusLarge
                        color: mine ? T.Theme.accent : T.Theme.bgCard

                        // 不换行时的自然宽度，用于让短消息的气泡贴合文字
                        Text {
                            id: bubbleMetrics
                            visible: false
                            textFormat: Text.PlainText
                            text: modelData.content
                            font: bubbleText.font
                        }
                        TextEdit {
                            id: bubbleText
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.topMargin: 9
                            anchors.bottomMargin: 9
                            readOnly: true
                            selectByMouse: true
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            text: modelData.content
                            color: bubble.mine ? T.Theme.textOnAccent : T.Theme.textPrimary
                            selectionColor: bubble.mine ? T.Theme.accentPressed : T.Theme.accent
                            selectedTextColor: T.Theme.textOnAccent
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                        }
                    }
                }

                Hint {
                    Layout.leftMargin: T.Theme.marginLarge
                    Layout.rightMargin: T.Theme.marginLarge
                    visible: WordHelper.chatBusy || WordHelper.chatError !== ""
                    color: WordHelper.chatBusy ? T.Theme.textSecondary : T.Theme.danger
                    text: WordHelper.chatBusy ? "正在思考…" : WordHelper.chatError
                }

                Item { Layout.preferredHeight: T.Theme.marginSmall }
            }
        }

        // 追问输入栏
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: T.Theme.marginMedium
            visible: root.hasCard && !WordHelper.busy
            spacing: T.Theme.marginSmall

            C.AppTextField {
                id: questionField
                Layout.fillWidth: true
                implicitHeight: 36
                maximumLength: 1000
                placeholderText: "继续提问，例如：再给我两个工作场景的例句"
                onAccepted: root.sendQuestion()
            }
            C.AppButton {
                Layout.preferredHeight: 36
                Layout.preferredWidth: 72
                primary: true
                enabled: !WordHelper.chatBusy && questionField.text.trim() !== ""
                text: "发送"
                onClicked: root.sendQuestion()
            }
        }
    }
}
