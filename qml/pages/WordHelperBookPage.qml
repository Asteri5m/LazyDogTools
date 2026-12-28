import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 单词助手单词本：搜索、筛选、标记掌握与删除
Rectangle {
    id: root
    color: T.Theme.bgSurface

    property var entries: []
    // 等待二次确认删除的条目
    property var confirmId: 0

    function reload() {
        var position = listView.contentY
        entries = WordHelper.words(searchField.text, filterControl.currentIndex)
        listView.contentY = Math.max(0, Math.min(position, listView.contentHeight - listView.height))
    }

    Component.onCompleted: reload()
    // 切回本页时刷新“多久后复习”
    onVisibleChanged: if (visible) reload()

    Connections {
        target: WordHelper
        function onWordsChanged() { root.reload() }
    }

    Timer {
        id: confirmTimer
        interval: 3000
        onTriggered: root.confirmId = 0
    }

    component Label: Text {
        textFormat: Text.PlainText
        elide: Text.ElideRight
        color: T.Theme.textPrimary
        font.family: T.Theme.fontPrimary
        font.pixelSize: T.Theme.fontSizeMedium
    }

    // 行内图标按钮：按钮默认使用箭头指针，这里与所在行保持一致
    component RowIconButton: C.IconButton {
        iconColor: T.Theme.textSecondary
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.margins: T.Theme.marginMedium
            spacing: T.Theme.marginMedium

            C.AppTextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: "搜索单词或释义"
                onTextChanged: root.reload()
            }
            C.SegmentedControl {
                id: filterControl
                options: ["全部", "学习中", "已掌握"]
                onActivated: root.reload()
            }
        }

        // 空状态：由铺满的 Item 承载，避免布局宽度收缩成文字宽度而偏左
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.entries.length === 0

            ColumnLayout {
                anchors.centerIn: parent
                spacing: T.Theme.marginMedium

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    color: T.Theme.textSecondary
                    text: searchField.text !== "" || filterControl.currentIndex > 0
                          ? "没有符合条件的内容" : "单词本还是空的，查过的单词会出现在这里"
                }
                C.AppButton {
                    Layout.alignment: Qt.AlignHCenter
                    visible: searchField.text === "" && filterControl.currentIndex === 0
                    text: "添加几个示例单词"
                    onClicked: WordHelper.addSamples()
                }
            }
        }

        ListView {
            id: listView
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: T.Theme.marginMedium
            Layout.rightMargin: T.Theme.marginMedium
            Layout.bottomMargin: T.Theme.marginMedium
            visible: root.entries.length > 0
            clip: true
            spacing: 6
            model: root.entries
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row
                width: listView.width
                height: 60
                radius: T.Theme.radiusLarge
                // 悬停用淡染加描边：固定的灰色会与半透明材质透出的背景混在一起；
                // 深色模式下主色可能也很暗，改用文字色
                readonly property color hoverTint: T.Theme.isDark ? T.Theme.textPrimary : T.Theme.accent
                color: rowHover.hovered ? Qt.tint(T.Theme.bgCard, Qt.alpha(hoverTint, 0.10))
                                        : T.Theme.bgCard
                border.width: 1
                border.color: rowHover.hovered ? Qt.alpha(hoverTint, 0.45) : T.Theme.bgCard

                // 光标移到行内按钮上时仍算悬停在本行；MouseArea 会被按钮遮挡
                HoverHandler { id: rowHover }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: WordHelper.openWord(modelData.id)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: T.Theme.marginLarge
                    anchors.rightMargin: T.Theme.marginMedium
                    spacing: T.Theme.marginSmall

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Label {
                                Layout.fillWidth: modelData.kind === "sentence"
                                text: modelData.text
                                font.weight: T.Theme.fontWeightMedium
                            }
                            Label {
                                Layout.fillWidth: true
                                visible: modelData.kind === "word"
                                text: modelData.phonetic || ""
                                font.family: "Segoe UI"
                                color: T.Theme.textTertiary
                                font.pixelSize: T.Theme.fontSizeSmall
                            }
                        }
                        Label {
                            Layout.fillWidth: true
                            text: modelData.summary
                            color: T.Theme.textSecondary
                            font.pixelSize: T.Theme.fontSizeSmall
                        }
                    }

                    Label {
                        text: modelData.due
                        color: modelData.due === "待复习" ? T.Theme.accent : T.Theme.textTertiary
                        font.pixelSize: T.Theme.fontSizeSmall
                    }
                    RowIconButton {
                        iconSource: "qrc:/ico/speaker.svg"
                        onClicked: WordHelper.speak(modelData.text)
                    }
                    RowIconButton {
                        iconSource: modelData.mastered ? "qrc:/ico/refresh.svg" : "qrc:/ico/check.svg"
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: modelData.mastered ? "重新学习" : "标记已掌握"
                        onClicked: WordHelper.setMastered(modelData.id, !modelData.mastered)
                    }
                    RowIconButton {
                        visible: root.confirmId !== modelData.id
                        iconSource: "qrc:/ico/close.svg"
                        iconSize: 14
                        ToolTip.visible: hovered
                        ToolTip.delay: 500
                        ToolTip.text: "删除"
                        onClicked: {
                            root.confirmId = modelData.id
                            confirmTimer.restart()
                        }
                    }
                    C.AppButton {
                        visible: root.confirmId === modelData.id
                        text: "确认删除"
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        onClicked: {
                            root.confirmId = 0
                            WordHelper.removeWord(modelData.id)
                        }
                    }
                }
            }
        }
    }
}
