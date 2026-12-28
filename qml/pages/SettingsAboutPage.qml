import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 关于页面：主页面 + 右侧滑入的二级页面（关于 / 更新历史 / 开源协议）
Item {
    id: root

    // 二级页面状态（切换侧边栏菜单后返回时重置为一级页面）
    property bool detailOpen: false
    property string detailTitle: ""
    property string detailKind: ""   // sections | feedback
    property var detailSections: []
    property var expandedSections: ({})
    property bool detailIsHtml: false
    // 切换二级页面时跳过展开/收起动画，避免新页面滑入瞬间出现旧展开项的收起动画
    property bool suppressDetailsAnimation: false
    // 反馈草稿尚未提交或正在提交
    readonly property bool hasUnsavedWork: feedbackPanel.hasUnsavedWork

    // 离开页面（切换侧边栏菜单）后再次返回时显示一级页面
    onVisibleChanged: {
        if (!visible) {
            detailOpen = false
            expandedSections = {}
            detailKind = ""
            feedbackPanel.reset()
        }
    }

    Timer {
        id: suppressDetailsTimer
        interval: 60
        onTriggered: root.suppressDetailsAnimation = false
    }

    // 页面底色：主页面淡出、二级页面滑动过程中不露出空白
    Rectangle {
        anchors.fill: parent
        color: T.Theme.bgSurface
    }

    // ===== 主页面 =====
    C.SpringScrollView {
        id: scroll
        anchors.fill: parent
        clip: true
        visible: opacity > 0
        opacity: root.detailOpen ? 0.0 : 1.0
        enabled: !root.detailOpen
        ScrollBar.vertical.policy: ScrollBar.AsNeeded
        background: Item {}

        Behavior on opacity {
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }

        ColumnLayout {
            width: scroll.availableWidth
            spacing: T.Theme.marginMedium

            // 应用图标 + 名称（居中）
            Column {
                Layout.fillWidth: true
                topPadding: T.Theme.marginXLarge
                spacing: 10

                // 圆角图标（iOS 风格，带柔和阴影）
                Rectangle {
                    width: 72
                    height: 72
                    radius: T.Theme.radiusXLarge
                    color: T.Theme.bgCard
                    anchors.horizontalCenter: parent.horizontalCenter

                    layer.enabled: true
                    layer.effect: DropShadow {
                        radius: 12
                        samples: 17
                        color: T.Theme.isDark ? "#1E000000" : "#12000000"
                        verticalOffset: 2
                    }

                    Image {
                        anchors.fill: parent
                        anchors.margins: 4
                        source: "qrc:/ico/favicon_64.ico"
                        fillMode: Image.PreserveAspectFit
                    }
                }

                Text {
                    text: "LazyDogTools"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: T.Theme.fontSizeXXLarge
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightSemibold
                    color: T.Theme.textPrimary
                }

                Text {
                    text: "版本 v" + Settings.currentVersion + " (" + Settings.buildDate + ")"
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    color: T.Theme.textSecondary
                }
            }

            // 信息卡片
            C.GroupBox {
                Layout.fillWidth: true
                Layout.leftMargin: T.Theme.marginMedium
                Layout.rightMargin: T.Theme.marginMedium

                ColumnLayout {
                    width: parent.width
                    spacing: 0

                    C.SettingsRow {
                        iconSource: "qrc:/ico/information-line.svg"
                        title: "关于"
                        C.AppButton {
                            primary: false
                            text: "查看"
                            onClicked: root.openDetail("关于", [
                                {
                                    label: "LazydogTools",
                                    content: Settings.readTextFile("qrc:/text/about-lazydogtools.html")
                                },
                                {
                                    label: "音频助手",
                                    content: Settings.readTextFile("qrc:/text/about-audiohelper.html")
                                },
                                {
                                    label: "电量助手",
                                    content: Settings.readTextFile("qrc:/text/about-batteryhelper.html")
                                },
                                {
                                    label: "单词助手",
                                    content: Settings.readTextFile("qrc:/text/about-wordhelper.html")
                                }
                            ], true)
                        }
                    }

                    C.Separator { Layout.fillWidth: true }

                    C.SettingsRow {
                        iconSource: "qrc:/ico/history-line.svg"
                        title: "更新历史"
                        C.AppButton {
                            primary: false
                            text: "查看"
                            onClicked: root.openDetail("更新历史",
                                root.splitVersions(Settings.readTextFile("qrc:/text/update_log.html")),
                                true)
                        }
                    }

                    C.Separator { Layout.fillWidth: true }

                    C.SettingsRow {
                        iconSource: "qrc:/ico/scales-line.svg"
                        title: "开源协议"
                        C.AppButton {
                            primary: false
                            text: "查看"
                            onClicked: root.openDetail("开源协议", [
                                {
                                    label: "LazydogTools",
                                    licenseType: "MIT",
                                    content: Settings.readTextFile("qrc:/text/license-mit.txt")
                                },
                                {
                                    label: "Qt",
                                    licenseType: "LGPL-3.0 / GPL-3.0",
                                    content: Settings.readTextFile("qrc:/text/license-qt.txt")
                                },
                                {
                                    label: "Remix Icon",
                                    licenseType: "Remix Icon License",
                                    content: Settings.readTextFile("qrc:/text/license-remix-icon.txt")
                                },
                                {
                                    label: "SQLite",
                                    licenseType: "Public Domain",
                                    content: Settings.readTextFile("qrc:/text/license-sqlite.txt")
                                },
                                {
                                    label: "FreeType",
                                    licenseType: "FTL / GPL-2.0",
                                    content: Settings.readTextFile("qrc:/text/license-freetype.txt")
                                },
                                {
                                    label: "HarfBuzz",
                                    licenseType: "MIT",
                                    content: Settings.readTextFile("qrc:/text/license-harfbuzz.txt")
                                },
                                {
                                    label: "libpng",
                                    licenseType: "libpng-2.0",
                                    content: Settings.readTextFile("qrc:/text/license-libpng.txt")
                                },
                                {
                                    label: "PCRE2",
                                    licenseType: "BSD-3-Clause",
                                    content: Settings.readTextFile("qrc:/text/license-pcre2.txt")
                                },
                                {
                                    label: "zlib",
                                    licenseType: "Zlib",
                                    content: Settings.readTextFile("qrc:/text/license-zlib.txt")
                                },
                                {
                                    label: "double-conversion",
                                    licenseType: "BSD-3-Clause",
                                    content: Settings.readTextFile("qrc:/text/license-double-conversion.txt")
                                }
                            ], false)
                        }
                    }

                    C.Separator { Layout.fillWidth: true }

                    C.SettingsRow {
                        iconSource: "qrc:/ico/chat-3-line.svg"
                        title: "反馈与建议"
                        C.AppButton {
                            primary: false
                            text: "查看"
                            onClicked: root.openFeedback()
                        }
                    }
                }
            }

            // 版权信息
            Text {
                text: "版权所有 © 2024-2026 Asteri5m"
                font.pixelSize: T.Theme.fontSizeSmall
                font.family: T.Theme.fontPrimary
                font.weight: T.Theme.fontWeightRegular
                color: T.Theme.textTertiary
                Layout.alignment: Qt.AlignHCenter
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                Layout.topMargin: T.Theme.marginLarge
            }

            Item { Layout.preferredHeight: T.Theme.marginLarge }
        }
    }

    // ===== 二级页面（从右侧滑入 / 滑出，左上角返回按钮 + 标题） =====
    Item {
        id: detailPage
        anchors.fill: parent
        visible: opacity > 0
        opacity: root.detailOpen ? 1.0 : 0.0
        enabled: root.detailOpen

        // 整页从右边缘平滑滑入，返回时向右滑出
        transform: Translate {
            x: root.detailOpen ? 0 : detailPage.width
            Behavior on x {
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }
        }
        Behavior on opacity {
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: T.Theme.marginMedium
                Layout.rightMargin: T.Theme.marginMedium
                Layout.topMargin: T.Theme.marginMedium
                Layout.preferredHeight: 40
                spacing: 6

                C.IconButton {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    iconSource: "qrc:/ico/back.svg"
                    iconSize: 15
                    hoverScale: 1.1
                    pressScale: 0.96
                    onClicked: {
                        if (root.detailKind === "feedback" && feedbackPanel.goBack())
                            return
                        root.closeDetail()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 8

                    Text {
                        Layout.alignment: Qt.AlignVCenter
                        text: root.detailKind === "feedback" ? feedbackPanel.pageTitle : root.detailTitle
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeLarge
                        font.weight: T.Theme.fontWeightSemibold
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }

                    Text {
                        Layout.alignment: Qt.AlignVCenter
                        visible: root.detailKind === "feedback" && feedbackPanel.headerSubtitle !== ""
                        text: root.detailKind === "feedback" ? feedbackPanel.headerSubtitle : ""
                        color: T.Theme.textTertiary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        elide: Text.ElideRight
                        renderType: Text.QtRendering
                    }

                    Item { Layout.fillWidth: true }
                }

                // 反馈页面的标题行操作按钮
                RowLayout {
                    visible: root.detailKind === "feedback"
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 0

                    C.IconButton {
                        visible: feedbackPanel.view === "list"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        iconSource: "qrc:/ico/refresh.svg"
                        iconSize: 15
                        tooltipText: "刷新进度"
                        hoverRotation: -30
                        clickRotation: -360
                        enabled: Feedback.records.length > 0 && !Feedback.refreshingAll
                        onClicked: feedbackPanel.refreshAllFromHeader()
                    }

                    C.IconButton {
                        visible: feedbackPanel.view === "list"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        iconSource: "qrc:/ico/delete-bin-line.svg"
                        iconSize: 15
                        tooltipText: "清空记录"
                        enabled: Feedback.records.length > 0
                        onClicked: feedbackPanel.askClear()
                    }

                    C.IconButton {
                        visible: feedbackPanel.view === "list"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        iconSource: "qrc:/ico/edit-line.svg"
                        iconSize: 15
                        tooltipText: "写反馈"
                        hoverScale: 1.05
                        pressScale: 0.96
                        onClicked: feedbackPanel.openCompose()
                    }

                    Button {
                        id: submitComposeButton
                        visible: feedbackPanel.view === "compose"
                        implicitWidth: submitRow.implicitWidth + 20
                        implicitHeight: 28
                        Layout.preferredHeight: 28
                        padding: 0

                        background: Rectangle {
                            radius: height / 2
                            color: submitComposeButton.down
                                   ? T.Theme.titlebarWashStrong
                                   : submitComposeButton.hovered ? T.Theme.titlebarWash : "transparent"
                            Behavior on color { ColorAnimation { duration: 100 } }
                        }

                        contentItem: Item {
                            implicitWidth: submitRow.implicitWidth
                            implicitHeight: submitRow.implicitHeight

                            Row {
                                id: submitRow
                                anchors.centerIn: parent
                                spacing: 4

                                Item {
                                    id: submitIconWrapper
                                    width: 15
                                    height: 15
                                    anchors.verticalCenter: parent.verticalCenter
                                    scale: submitComposeButton.down
                                           ? 0.96
                                           : (submitComposeButton.hovered ? 1.05 : 1.0)
                                    Behavior on scale {
                                        NumberAnimation { duration: 140; easing.type: Easing.OutQuad }
                                    }

                                    Image {
                                        id: submitIcon
                                        anchors.fill: parent
                                        source: "qrc:/ico/send-plane-line.svg"
                                        sourceSize: Qt.size(15, 15)
                                        fillMode: Image.PreserveAspectFit
                                        visible: false
                                    }
                                    ColorOverlay {
                                        anchors.fill: submitIcon
                                        source: submitIcon
                                        color: submitComposeButton.hovered
                                               ? T.Theme.accentHover : T.Theme.accent
                                        Behavior on color { ColorAnimation { duration: 100 } }
                                    }
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "提交"
                                    color: submitComposeButton.hovered
                                           ? T.Theme.accentHover : T.Theme.accent
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    font.weight: T.Theme.fontWeightMedium
                                    renderType: Text.QtRendering
                                }
                            }
                        }

                        onClicked: feedbackPanel.submitCompose()
                    }

                    C.IconButton {
                        visible: feedbackPanel.view === "detail"
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        iconSource: "qrc:/ico/refresh.svg"
                        iconSize: 15
                        tooltipText: "刷新进度"
                        hoverRotation: -30
                        clickRotation: -360
                        enabled: !feedbackPanel.refreshingCurrent
                        onClicked: feedbackPanel.doRefreshCurrent()
                    }

                    C.IconButton {
                        visible: feedbackPanel.view === "detail"
                                 && ((feedbackPanel.recordData && feedbackPanel.recordData.url) || "") !== ""
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28
                        iconSource: "qrc:/ico/github-line.svg"
                        iconSize: 15
                        tooltipText: "在 GitHub 查看"
                        onClicked: feedbackPanel.openRecordUrl()
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ScrollView {
                    id: sectionScroll
                    anchors.fill: parent
                    anchors.leftMargin: T.Theme.marginMedium
                    anchors.rightMargin: 0
                    anchors.topMargin: 8
                    anchors.bottomMargin: T.Theme.marginMedium
                    visible: root.detailKind !== "feedback"
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    // 内容高度由 Column 精确求和，滚动时滚动条长度稳定不跳动
                    Column {
                        id: sectionColumn
                        width: sectionScroll.availableWidth - T.Theme.marginMedium
                        spacing: 8

                        Repeater {
                            model: root.detailSections

                            // 列表模式：点击条目下拉展示内容；滚动仅用于浏览，不会自动收起
                            delegate: Rectangle {
                                id: sectionCard
                                required property var modelData
                                required property int index
                                readonly property bool expanded: root.expandedSections[index] === true
                                property real detailsProgress: expanded ? 1.0 : 0.0

                                width: sectionColumn.width
                                height: headerItem.height + detailsProgress * contentArea.height
                                radius: T.Theme.radiusMedium
                                color: headerMouse.containsMouse ? T.Theme.fillTertiary : T.Theme.bgCard
                                border.width: 1
                                border.color: T.Theme.separator
                                clip: true

                                Behavior on detailsProgress {
                                    enabled: !root.suppressDetailsAnimation
                                    NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                                }
                                Behavior on color { ColorAnimation { duration: 120 } }

                                Item {
                                    id: headerItem
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    height: 48

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.alignment: Qt.AlignVCenter
                                            text: sectionCard.modelData.label
                                            color: T.Theme.textPrimary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeMedium
                                            font.weight: T.Theme.fontWeightMedium
                                            elide: Text.ElideRight
                                            renderType: Text.QtRendering
                                        }

                                        Text {
                                            visible: (sectionCard.modelData.licenseType
                                                      || sectionCard.modelData.date || "") !== ""
                                            Layout.alignment: Qt.AlignVCenter
                                            text: sectionCard.modelData.licenseType
                                                  || sectionCard.modelData.date || ""
                                            color: T.Theme.textTertiary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            renderType: Text.QtRendering
                                        }

                                        Item {
                                            Layout.alignment: Qt.AlignVCenter
                                            Layout.preferredWidth: 14
                                            Layout.preferredHeight: 14
                                            rotation: sectionCard.expanded ? 0 : -90
                                            Behavior on rotation {
                                                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                                            }

                                            Image {
                                                id: sectionChevron
                                                anchors.fill: parent
                                                source: "qrc:/ico/chevron-down.svg"
                                                sourceSize: Qt.size(14, 14)
                                                fillMode: Image.PreserveAspectFit
                                                visible: false
                                            }
                                            ColorOverlay {
                                                anchors.fill: sectionChevron
                                                source: sectionChevron
                                                color: T.Theme.textTertiary
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: headerMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.toggleSection(sectionCard.index)
                                    }
                                }

                                Item {
                                    id: contentArea
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: headerItem.bottom
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    height: contentText.implicitHeight + 18
                                    opacity: sectionCard.detailsProgress
                                    clip: true

                                    Text {
                                        id: contentText
                                        width: parent.width
                                        y: 2
                                        // 仅在展开时渲染富文本，避免打开二级页面时一次性排版全部折叠内容造成卡顿
                                        text: (sectionCard.expanded || sectionCard.detailsProgress > 0)
                                              ? (sectionCard.modelData.content || "") : ""
                                        textFormat: root.detailIsHtml ? Text.RichText : Text.PlainText
                                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                        color: T.Theme.textPrimary
                                        linkColor: T.Theme.accent
                                        font.family: T.Theme.fontPrimary
                                        font.weight: T.Theme.fontWeightRegular
                                        font.pixelSize: T.Theme.fontSizeMedium
                                        renderType: Text.QtRendering
                                        onLinkActivated: (link) => Qt.openUrlExternally(link)
                                    }
                                }
                            }
                        }
                    }
                }

                C.FeedbackPanel {
                    id: feedbackPanel
                    anchors.fill: parent
                    visible: root.detailKind === "feedback"
                    enabled: root.detailKind === "feedback"
                    onRequestClose: root.closeDetail()
                }
            }
        }
    }

    function openDetail(title, sections, isHtml) {
        // 清理末尾空白与空段落，避免内容底部多出一个空行
        var cleaned = []
        for (var i = 0; i < sections.length; ++i) {
            var src = sections[i] || {}
            var content = (src.content || "").replace(/\s+$/, "")
            if (isHtml) {
                var emptyTail = /<p>(?:\s|&nbsp;)*<\/p>\s*$/i
                while (emptyTail.test(content))
                    content = content.replace(emptyTail, "").replace(/\s+$/, "")
            }
            var item = {}
            for (var k in src)
                item[k] = src[k]
            item.content = content
            cleaned.push(item)
        }
        // 立即重置展开状态（不做收起动画），避免滑入瞬间看到旧展开项的收起动画
        suppressDetailsAnimation = true
        detailKind = "sections"
        detailTitle = title
        detailIsHtml = isHtml
        detailSections = cleaned
        expandedSections = {}
        detailOpen = true
        if (sectionScroll.contentItem)
            sectionScroll.contentItem.contentY = 0
        suppressDetailsTimer.restart()
    }

    function openFeedback() {
        suppressDetailsAnimation = true
        feedbackPanel.reset()
        detailKind = "feedback"
        detailTitle = "反馈与建议"
        detailIsHtml = false
        detailSections = []
        expandedSections = {}
        detailOpen = true
        suppressDetailsTimer.restart()
    }

    function closeDetail() {
        detailOpen = false
    }

    function toggleSection(index) {
        var next = {}
        for (var k in expandedSections)
            next[k] = expandedSections[k]
        if (next[index])
            delete next[index]
        else
            next[index] = true
        expandedSections = next
    }

    // 按 <h1> 标题拆分更新日志：每个版本一个条目，解析 data-date 作为发布日期
    function splitVersions(html) {
        var result = []
        var re = /<h1([^>]*)>([\s\S]*?)<\/h1>/gi
        var matches = []
        var m
        while ((m = re.exec(html)) !== null) {
            var dateMatch = /data-date\s*=\s*"([^"]*)"/i.exec(m[1] || "")
            matches.push({
                start: m.index,
                contentStart: re.lastIndex,
                titleHtml: m[2],
                date: dateMatch ? dateMatch[1] : ""
            })
        }
        for (var i = 0; i < matches.length; ++i) {
            var end = (i + 1 < matches.length) ? matches[i + 1].start : html.length
            var content = html.substring(matches[i].contentStart, end)
                    .replace(/\s*<hr\s*\/?>\s*$/i, "")
                    .trim()
            result.push({
                label: stripTags(matches[i].titleHtml).trim(),
                date: matches[i].date,
                content: content
            })
        }
        if (result.length === 0 && html.length > 0)
            result.push({ label: "更新历史", date: "", content: html })
        return result
    }

    function stripTags(html) {
        return html.replace(/<[^>]*>/g, "")
    }
}
