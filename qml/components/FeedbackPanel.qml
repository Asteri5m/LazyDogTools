import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T

// 反馈面板：列表 / 提交新反馈 / 反馈详情
Item {
    id: root

    property string view: "list"          // list | compose | detail
    property int currentNumber: 0

    readonly property string pageTitle: view === "compose" ? "提交新反馈"
                                       : view === "detail" ? "反馈详情"
                                       : "反馈与建议"
    readonly property string headerSubtitle: view === "list"
                                             ? "共 " + Feedback.records.length + " 条记录" : ""
    readonly property var categories: Feedback.categories
    readonly property var recordData: {
        var _records = Feedback.records
        return Feedback.record(currentNumber) || ({})
    }

    // 提交表单
    property string composeCategory: "bug"
    property string composeTitle: ""
    property string composeContent: ""
    property string composeContact: ""
    property var composeImages: []
    property var selectedDeviceIds: []
    property bool diagnosticAllDevices: false
    property bool collectingDiagnostics: false
    property var batteryDevices: []

    readonly property bool canSubmit: composeTitle.trim().length >= 2
                                      && composeContent.trim().length >= 5
                                      && !Feedback.submitting
                                      && !collectingDiagnostics

    // 详情
    property bool refreshingCurrent: false
    property bool appending: false
    property string appendText: ""
    property var appendImages: []
    property bool appendExpanded: false
    property real appendProgress: appendExpanded ? 1.0 : 0.0

    // 有未提交的草稿或正在提交（窗口据此决定关闭后是否保留）
    // 追加内容离开详情页后不再保留，只在详情页打开时计入
    readonly property bool hasUnsavedWork: composeTitle !== "" || composeContent !== ""
                                           || composeContact !== "" || composeImages.length > 0
                                           || (view === "detail" && (appendText !== "" || appendImages.length > 0))
                                           || collectingDiagnostics || appending || Feedback.submitting

    // 删除确认
    property string pendingConfirmAction: ""
    property int pendingConfirmNumber: 0

    Behavior on appendProgress {
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    signal requestClose()

    function showToast(text, error) {
        toast.showToast(text, error === true)
    }

    function formatTime(iso) {
        if (!iso)
            return ""
        var d = new Date(iso)
        if (isNaN(d.getTime()))
            return iso
        return Qt.formatDateTime(d, "yyyy-MM-dd HH:mm")
    }

    function stateText(rec) {
        if (!rec)
            return ""
        if (rec.state === "closed") {
            if (rec.stateReason === "completed")
                return "已完成"
            if (rec.stateReason === "not_planned")
                return "未计划"
            return "已关闭"
        }
        return "处理中"
    }

    function canAppend(rec) {
        if (!rec)
            return false
        if (rec.state === "closed" || rec.locked)
            return false
        return rec.canAppend !== false
    }

    function commentSourceText(source) {
        if (source === "user")
            return "我的追加"
        if (source === "community")
            return "社区回复"
        return "官方回复"
    }

    function refreshBatteryDevices() {
        batteryDevices = BatteryHelper.devices()
    }

    function batteryDeviceMeta(device) {
        if (!device)
            return ""
        var parts = []
        if (device.typeName)
            parts.push(device.typeName)
        if (device.connection)
            parts.push(device.connection)
        if (device.state === "online")
            parts.push("在线")
        else if (device.state === "unadapted")
            parts.push("未适配")
        else
            parts.push("未连接")
        return parts.join(" · ")
    }

    function diagnosticButtonText() {
        if (diagnosticAllDevices)
            return "没有我的设备"
        if (selectedDeviceIds.length > 0)
            return "已选 " + selectedDeviceIds.length + " 个设备"
        return "添加诊断数据"
    }

    function toggleDevice(id) {
        var arr = selectedDeviceIds.slice()
        var idx = arr.indexOf(id)
        if (idx >= 0)
            arr.splice(idx, 1)
        else
            arr.push(id)
        selectedDeviceIds = arr
        diagnosticAllDevices = false
    }

    function toggleAllDevices() {
        diagnosticAllDevices = !diagnosticAllDevices
        if (diagnosticAllDevices)
            selectedDeviceIds = []
    }

    function reset() {
        view = "list"
        refreshingCurrent = false
        appending = false
        appendExpanded = false
        collectingDiagnostics = false
        diagPopup.close()
        confirmDialog.close()
    }

    function goBack() {
        if (view !== "list") {
            view = "list"
            diagPopup.close()
            return true
        }
        return false
    }

    function openCompose() {
        refreshBatteryDevices()
        view = "compose"
    }

    function openRecord(number) {
        currentNumber = number
        clearAppendForm()
        view = "detail"
        refreshingCurrent = true
        Feedback.refreshRecord(number)
    }

    function sendFeedback(diagnostics) {
        Feedback.submitFeedback(composeCategory, composeTitle.trim(), composeContent.trim(),
                                composeContact.trim(), diagnostics, composeImages)
    }

    function submitCompose() {
        if (Feedback.submitting) {
            showToast("正在提交，请稍候")
            return
        }
        if (collectingDiagnostics) {
            showToast("正在收集诊断数据，请稍候")
            return
        }
        var title = composeTitle.trim()
        var content = composeContent.trim()
        if (title.length < 2) {
            showToast("请填写反馈标题（至少 2 个字）", true)
            return
        }
        if (content.length < 5) {
            showToast("请填写详细描述（至少 5 个字）", true)
            return
        }
        if (composeCategory === "device"
                && (diagnosticAllDevices || selectedDeviceIds.length > 0)) {
            if (diagnosticAllDevices) {
                collectingDiagnostics = true
                showToast("正在收集全部设备诊断数据...")
                BatteryHelper.collectAllDiagnostics()
                return
            }
            var ids = selectedDeviceIds.slice()
            if (ids.length > 0) {
                collectingDiagnostics = true
                showToast("正在收集诊断数据...")
                BatteryHelper.collectDiagnostics(ids)
                return
            }
        }
        sendFeedback([])
    }

    function clearComposeForm() {
        composeTitle = ""
        composeContent = ""
        composeContact = ""
        composeContentArea.text = ""
        composeImages = []
        selectedDeviceIds = []
        diagnosticAllDevices = false
    }

    function clearAppendForm() {
        appendText = ""
        appendArea.text = ""
        appendImages = []
        appendExpanded = false
    }

    function refreshAllFromHeader() {
        if (Feedback.refreshingAll || Feedback.records.length === 0)
            return
        Feedback.refreshAll()
    }

    function doRefreshCurrent() {
        if (currentNumber <= 0 || refreshingCurrent)
            return
        refreshingCurrent = true
        Feedback.refreshRecord(currentNumber)
    }

    function openRecordUrl() {
        if (recordData && recordData.url)
            Qt.openUrlExternally(recordData.url)
    }

    function doAppend() {
        if (appending || !canAppend(recordData))
            return
        var content = appendText.trim()
        if (content.length < 2) {
            showToast("请填写追加内容（至少 2 个字）", true)
            return
        }
        appending = true
        Feedback.appendComment(currentNumber, content, appendImages)
    }

    function askDelete(number) {
        pendingConfirmAction = "delete"
        pendingConfirmNumber = number
        confirmDialog.open()
    }

    function askClear() {
        pendingConfirmAction = "clear"
        pendingConfirmNumber = 0
        confirmDialog.open()
    }

    function confirmDelete() {
        if (pendingConfirmAction === "delete") {
            Feedback.removeRecord(pendingConfirmNumber)
            showToast("已清除本地记录")
            if (view === "detail" && currentNumber === pendingConfirmNumber) {
                currentNumber = 0
                view = "list"
            }
        } else if (pendingConfirmAction === "clear") {
            Feedback.clearRecords()
            showToast("已清空反馈记录")
            if (view === "detail") {
                currentNumber = 0
                view = "list"
            }
        }
        confirmDialog.close()
    }

    // ============ 图片处理 ============
    readonly property var imageExts: ["png", "jpg", "jpeg", "webp", "gif"]

    function isImagePath(path) {
        var lower = (path || "").toLowerCase()
        for (var i = 0; i < imageExts.length; ++i) {
            var suffix = "." + imageExts[i]
            if (lower.length > suffix.length
                    && lower.lastIndexOf(suffix) === lower.length - suffix.length)
                return true
        }
        return false
    }

    function addImages(paths, target) {
        var current = target === "compose" ? composeImages.slice() : appendImages.slice()
        for (var i = 0; i < paths.length; ++i) {
            var path = paths[i]
            if (!path || !isImagePath(path)) {
                if (path)
                    showToast("仅支持 PNG/JPG/WebP/GIF 图片", true)
                continue
            }
            if (current.length >= 3) {
                showToast("最多只能添加 3 张截图", true)
                break
            }
            if (current.indexOf(path) < 0)
                current.push(path)
        }
        if (target === "compose")
            composeImages = current
        else
            appendImages = current
    }

    function removeImage(target, index) {
        var current = target === "compose" ? composeImages.slice() : appendImages.slice()
        if (index >= 0 && index < current.length)
            current.splice(index, 1)
        if (target === "compose")
            composeImages = current
        else
            appendImages = current
    }

    function pasteClipboardImage(target) {
        var path = Feedback.captureClipboardImage()
        if (path) {
            addImages([path], target)
            return true
        }
        return false
    }

    function handleDrop(drop, target) {
        var paths = []
        for (var i = 0; i < drop.urls.length; ++i) {
            var path = Feedback.localPathFromUrl(drop.urls[i].toString())
            if (path)
                paths.push(path)
        }
        addImages(paths, target)
    }

    function openImagePicker(target) {
        imageDialog.target = target
        imageDialog.open()
    }

    Connections {
        target: Feedback

        function onSubmitFinished(ok, number, message) {
            if (ok) {
                root.clearComposeForm()
                root.currentNumber = number
                root.clearAppendForm()
                root.view = "detail"
                root.refreshingCurrent = true
                Feedback.refreshRecord(number)
                root.showToast(message)
            } else {
                root.showToast(message, true)
            }
        }

        function onRefreshFinished(number, ok, message) {
            if (number !== root.currentNumber)
                return
            root.refreshingCurrent = false
            if (root.view === "detail")
                root.showToast(ok ? "已刷新处理进度" : message, !ok)
        }

        function onRefreshAllFinished(okCount, failCount) {
            if (failCount === 0)
                root.showToast(okCount > 0 ? "已刷新 " + okCount + " 条记录" : "已刷新")
            else
                root.showToast("刷新完成：" + okCount + " 条成功，" + failCount + " 条失败", true)
        }

        function onAppendFinished(number, ok, message) {
            // 提交期间可能已打开其他记录，先复位提交状态
            root.appending = false
            if (number !== root.currentNumber)
                return
            if (ok) {
                root.clearAppendForm()
                root.showToast(message)
            } else {
                root.showToast(message, true)
            }
        }
    }

    Connections {
        target: BatteryHelper

        function onDevicesChanged() {
            root.refreshBatteryDevices()
        }

        function onFeedbackDiagnosticsReady(ok, items, message) {
            if (!root.collectingDiagnostics)
                return
            root.collectingDiagnostics = false
            if (!ok) {
                root.showToast(message !== "" ? message : "收集诊断数据失败", true)
                return
            }
            root.sendFeedback(items)
        }
    }

    Component.onCompleted: refreshBatteryDevices()

    // ================= 列表视图 =================
    Item {
        id: listPage
        anchors.fill: parent
        visible: opacity > 0
        enabled: root.view === "list"
        opacity: root.view === "list" ? 1.0 : 0.0
        transform: Translate {
            x: root.view === "list" ? 0 : -20
            Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        // 空状态
        Item {
            anchors.fill: parent
            visible: Feedback.records.length === 0

            Column {
                anchors.centerIn: parent
                spacing: 10

                Item {
                    width: 40
                    height: 40
                    anchors.horizontalCenter: parent.horizontalCenter

                    Image {
                        id: emptyIcon
                        anchors.fill: parent
                        source: "qrc:/ico/chat-3-line.svg"
                        sourceSize: Qt.size(40, 40)
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }
                    ColorOverlay {
                        anchors.fill: emptyIcon
                        source: emptyIcon
                        color: T.Theme.textTertiary
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "还没有反馈记录"
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    renderType: Text.QtRendering
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "点击右上角按钮提交问题、建议或设备适配需求"
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    renderType: Text.QtRendering
                }
            }
        }

        ScrollView {
            id: listScroll
            anchors.fill: parent
            anchors.bottomMargin: 6
            visible: Feedback.records.length > 0
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            background: Item {}

            Item {
                width: listScroll.availableWidth
                height: listColumn.height + 24

                Column {
                    id: listColumn
                    x: T.Theme.marginMedium
                    y: 8
                    width: parent.width - T.Theme.marginMedium * 2
                    spacing: 8

                    Repeater {
                    model: Feedback.records

                    delegate: Rectangle {
                        id: recordCard
                        required property var modelData
                        required property int index

                        x: 4
                        width: listColumn.width - 8
                        height: Math.ceil(cardRow.implicitHeight + 20)
                        radius: T.Theme.radiusMedium
                        color: (cardMouse.containsMouse || deleteButton.hovered)
                               ? T.Theme.fillTertiary : T.Theme.bgCard
                        border.width: 1
                        border.color: T.Theme.separator
                        clip: true

                        Behavior on color { ColorAnimation { duration: 120 } }

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.openRecord(recordCard.modelData.number)
                        }

                        RowLayout {
                            id: cardRow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 6
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                RowLayout {
                                    spacing: 6

                                    Rectangle {
                                        visible: (recordCard.modelData.categoryLabel || "") !== ""
                                        implicitHeight: 18
                                        implicitWidth: categoryText.implicitWidth + 12
                                        radius: 9
                                        color: T.Theme.fillTertiary

                                        Text {
                                            id: categoryText
                                            anchors.centerIn: parent
                                            text: recordCard.modelData.categoryLabel || ""
                                            color: T.Theme.textSecondary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                        }
                                    }

                                    Rectangle {
                                        implicitHeight: 18
                                        implicitWidth: stateTextItem.implicitWidth + 12
                                        radius: 9
                                        color: recordCard.modelData.state === "closed"
                                               ? T.Theme.fillTertiary : T.Theme.accent

                                        Text {
                                            id: stateTextItem
                                            anchors.centerIn: parent
                                            text: root.stateText(recordCard.modelData)
                                            color: recordCard.modelData.state === "closed"
                                                   ? T.Theme.textTertiary : T.Theme.textOnAccent
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            font.weight: T.Theme.fontWeightMedium
                                        }
                                    }

                                    Item { Layout.fillWidth: true }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: recordCard.modelData.title || ""
                                    color: T.Theme.textPrimary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    font.weight: T.Theme.fontWeightMedium
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: "#" + (recordCard.modelData.number || 0)
                                          + " · " + root.formatTime(recordCard.modelData.createdAt)
                                          + " · "
                                          + (recordCard.modelData.comments
                                             ? recordCard.modelData.comments.length : 0) + " 条回复"
                                    color: T.Theme.textTertiary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                            }

                            IconButton {
                                id: deleteButton
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                                iconSource: "qrc:/ico/delete-bin-line.svg"
                                iconSize: 14
                                iconColor: T.Theme.textTertiary
                                hoverIconColor: T.Theme.danger
                                hoverWashColor: Qt.rgba(T.Theme.danger.r, T.Theme.danger.g,
                                                        T.Theme.danger.b, 0.12)
                                onClicked: root.askDelete(recordCard.modelData.number)
                            }
                        }
                    }
                }

                    Item { width: 1; height: 8 }
                }
            }
        }
    }

    // ================= 提交新反馈视图 =================
    Item {
        id: composePage
        anchors.fill: parent
        visible: opacity > 0
        enabled: root.view === "compose"
        opacity: root.view === "compose" ? 1.0 : 0.0
        transform: Translate {
            x: root.view === "compose" ? 0 : composePage.width
            Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        ScrollView {
            id: composeScroll
            anchors.fill: parent
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            background: Item {}

            ColumnLayout {
                x: T.Theme.marginMedium
                y: 6
                width: composeScroll.availableWidth - T.Theme.marginMedium * 2
                spacing: 10

                // 反馈类型 + 添加诊断数据
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        spacing: 5

                        Text {
                            text: "反馈类型"
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }

                        AppComboBox {
                            id: categoryBox
                            outlined: true
                            Layout.preferredWidth: 160
                            Layout.preferredHeight: 30
                            model: {
                                var out = []
                                for (var i = 0; i < root.categories.length; ++i)
                                    out.push(root.categories[i].label)
                                return out
                            }
                            currentIndex: {
                                for (var i = 0; i < root.categories.length; ++i) {
                                    if (root.categories[i].key === root.composeCategory)
                                        return i
                                }
                                return 0
                            }
                            onActivated: (index) => {
                                if (index >= 0 && index < root.categories.length)
                                    root.composeCategory = root.categories[index].key
                            }
                        }
                    }

                    Rectangle {
                        visible: root.composeCategory === "device"
                        Layout.alignment: Qt.AlignBottom
                        Layout.preferredWidth: diagRow.implicitWidth + 24
                        Layout.preferredHeight: 30
                        radius: 15
                        color: diagMouse.containsMouse ? T.Theme.fillTertiary : T.Theme.bgCard
                        border.width: 1
                        border.color: diagMouse.containsMouse ? T.Theme.accent : T.Theme.separator

                        Behavior on color { ColorAnimation { duration: 120 } }

                        RowLayout {
                            id: diagRow
                            anchors.centerIn: parent
                            spacing: 5

                            Item {
                                Layout.preferredWidth: 14
                                Layout.preferredHeight: 14
                                Layout.alignment: Qt.AlignVCenter

                                Image {
                                    id: diagIcon
                                    anchors.fill: parent
                                    source: "qrc:/ico/diagnostic.svg"
                                    sourceSize: Qt.size(14, 14)
                                    fillMode: Image.PreserveAspectFit
                                    visible: false
                                }
                                ColorOverlay {
                                    anchors.fill: diagIcon
                                    source: diagIcon
                                    color: T.Theme.textPrimary
                                }
                            }

                            Text {
                                Layout.alignment: Qt.AlignVCenter
                                text: root.diagnosticButtonText()
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.weight: T.Theme.fontWeightMedium
                                renderType: Text.QtRendering
                            }
                        }

                        MouseArea {
                            id: diagMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.refreshBatteryDevices()
                                diagPopup.open()
                            }
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                // 标题
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            Layout.fillWidth: true
                            text: "标题"
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }
                        Text {
                            text: root.composeTitle.length + "/80"
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }
                    }

                    TextField {
                        id: titleField
                        ContextMenu.menu: TextContextMenu { editor: titleField }
                        Layout.fillWidth: true
                        implicitHeight: 34
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 0
                        bottomPadding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        placeholderText: "简要描述问题或建议（必填）"
                        placeholderTextColor: T.Theme.textTertiary
                        color: T.Theme.textPrimary
                        selectionColor: T.Theme.accent
                        selectedTextColor: T.Theme.textOnAccent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        maximumLength: 80
                        text: root.composeTitle
                        onTextEdited: root.composeTitle = text
                        background: Rectangle {
                            radius: T.Theme.radiusMedium
                            color: T.Theme.bgCard
                            border.width: titleField.activeFocus ? 2 : 1
                            border.color: titleField.activeFocus ? T.Theme.accent : T.Theme.separator
                        }
                    }
                }

                // 详细描述
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: "详细描述"
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }

                        IconButton {
                            Layout.preferredWidth: 26
                            Layout.preferredHeight: 26
                            iconSource: "qrc:/ico/image-add-line.svg"
                            iconSize: 15
                            tooltipText: "添加截图"
                            enabled: root.composeImages.length < 3
                            onClicked: root.openImagePicker("compose")
                        }

                        Text {
                            text: root.composeContent.length + "/2000"
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(120, composeContentArea.contentHeight + 22)
                        radius: T.Theme.radiusMedium
                        color: T.Theme.bgCard
                        border.width: composeContentArea.activeFocus ? 2 : 1
                        border.color: composeContentArea.activeFocus ? T.Theme.accent : T.Theme.separator

                        TextArea {
                            id: composeContentArea
                            ContextMenu.menu: TextContextMenu { editor: composeContentArea }
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            anchors.topMargin: 8
                            wrapMode: TextEdit.Wrap
                            placeholderText: "请描述问题现象、复现步骤或建议内容...\n支持拖动或粘贴（Ctrl+V）添加截图"
                            placeholderTextColor: T.Theme.textTertiary
                            color: T.Theme.textPrimary
                            selectionColor: T.Theme.accent
                            selectedTextColor: T.Theme.textOnAccent
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            onTextChanged: {
                                if (text.length > 2000) {
                                    var trimmed = text.substring(0, 2000)
                                    text = trimmed
                                    return
                                }
                                if (root.composeContent !== text)
                                    root.composeContent = text
                            }
                            Keys.onPressed: (event) => {
                                if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_V) {
                                    if (root.pasteClipboardImage("compose")) {
                                        event.accepted = true
                                        return
                                    }
                                }
                            }
                            background: Item {}
                        }

                        DropArea {
                            anchors.fill: parent
                            onEntered: (drag) => {
                                if (drag.hasUrls)
                                    drag.accept(Qt.CopyAction)
                            }
                            onDropped: (drop) => {
                                if (drop.hasUrls) {
                                    root.handleDrop(drop, "compose")
                                    drop.accept(Qt.CopyAction)
                                }
                            }
                        }
                    }

                    // 已选截图
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.composeImages.length > 0
                        spacing: 8

                        Repeater {
                            model: root.composeImages

                            delegate: Item {
                                id: composeThumb
                                required property var modelData
                                required property int index

                                Layout.preferredWidth: 54
                                Layout.preferredHeight: 54

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.rightMargin: 2
                                    anchors.topMargin: 2
                                    radius: T.Theme.radiusSmall
                                    color: T.Theme.fillTertiary
                                    border.width: 1
                                    border.color: T.Theme.separator
                                    clip: true

                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        source: Feedback.localFileUrl(composeThumb.modelData)
                                        sourceSize: Qt.size(104, 104)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }
                                }

                                IconButton {
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    width: 18
                                    height: 18
                                    iconSource: "qrc:/ico/win-close.svg"
                                    iconSize: 8
                                    washBackground: false
                                    iconColor: T.Theme.textPrimary
                                    onClicked: root.removeImage("compose", composeThumb.index)
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }
                }

                // 联系方式
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5

                    Text {
                        text: "联系方式（可选）"
                        color: T.Theme.textSecondary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeSmall
                        renderType: Text.QtRendering
                    }

                    TextField {
                        id: contactField
                        ContextMenu.menu: TextContextMenu { editor: contactField }
                        Layout.fillWidth: true
                        implicitHeight: 34
                        leftPadding: 12
                        rightPadding: 12
                        topPadding: 0
                        bottomPadding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        placeholderText: "邮箱或 GitHub 用户名，便于跟进反馈"
                        placeholderTextColor: T.Theme.textTertiary
                        color: T.Theme.textPrimary
                        selectionColor: T.Theme.accent
                        selectedTextColor: T.Theme.textOnAccent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        maximumLength: 120
                        text: root.composeContact
                        onTextEdited: root.composeContact = text
                        background: Rectangle {
                            radius: T.Theme.radiusMedium
                            color: T.Theme.bgCard
                            border.width: contactField.activeFocus ? 2 : 1
                            border.color: contactField.activeFocus
                                          ? T.Theme.accent : T.Theme.separator
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "反馈会提交到 GitHub Issue，并自动附带应用版本与系统信息（不含个人隐私）。"
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    renderType: Text.QtRendering
                }

                Item { Layout.preferredHeight: 8 }
            }
        }
    }

    // ================= 反馈详情视图 =================
    Item {
        id: detailPage
        anchors.fill: parent
        visible: opacity > 0
        enabled: root.view === "detail"
        opacity: root.view === "detail" ? 1.0 : 0.0
        transform: Translate {
            x: root.view === "detail" ? 0 : detailPage.width
            Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
        }
        Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

        ScrollView {
            id: detailScroll
            anchors.fill: parent
            clip: true
            contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded
            background: Item {}

            ColumnLayout {
                id: detailColumn
                x: T.Theme.marginMedium
                y: 8
                width: detailScroll.availableWidth - T.Theme.marginMedium * 2
                spacing: 10

                // 基本信息卡片
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.ceil(infoColumn.implicitHeight + 24)
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgCard
                    border.width: 1
                    border.color: T.Theme.separator

                    ColumnLayout {
                        id: infoColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 8

                        Text {
                            Layout.fillWidth: true
                            text: (root.recordData && root.recordData.title) || ""
                            color: T.Theme.textPrimary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            font.weight: T.Theme.fontWeightSemibold
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            renderType: Text.QtRendering
                        }

                        RowLayout {
                            spacing: 6

                            Rectangle {
                                visible: ((root.recordData && root.recordData.categoryLabel) || "") !== ""
                                implicitHeight: 18
                                implicitWidth: detailCategoryText.implicitWidth + 12
                                radius: 9
                                color: T.Theme.fillTertiary

                                Text {
                                    id: detailCategoryText
                                    anchors.centerIn: parent
                                    text: (root.recordData && root.recordData.categoryLabel) || ""
                                    color: T.Theme.textSecondary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                }
                            }

                            Rectangle {
                                implicitHeight: 18
                                implicitWidth: detailStateText.implicitWidth + 12
                                radius: 9
                                color: (root.recordData && root.recordData.state === "closed")
                                       ? T.Theme.fillTertiary : T.Theme.accent

                                Text {
                                    id: detailStateText
                                    anchors.centerIn: parent
                                    text: root.stateText(root.recordData)
                                    color: (root.recordData && root.recordData.state === "closed")
                                           ? T.Theme.textTertiary : T.Theme.textOnAccent
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeSmall
                                    font.weight: T.Theme.fontWeightMedium
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "#" + ((root.recordData && root.recordData.number) || 0)
                                  + " · 创建于 " + root.formatTime(root.recordData && root.recordData.createdAt)
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }
                    }
                }

                // 反馈内容
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.ceil(contentColumn.implicitHeight + 24)
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgCard
                    border.width: 1
                    border.color: T.Theme.separator

                    ColumnLayout {
                        id: contentColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 6

                        Text {
                            text: "反馈内容"
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            font.weight: T.Theme.fontWeightMedium
                            renderType: Text.QtRendering
                        }

                        Text {
                            Layout.fillWidth: true
                            text: (root.recordData && root.recordData.content) || ""
                            color: T.Theme.textPrimary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            textFormat: Text.PlainText
                            renderType: Text.QtRendering
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            visible: ((root.recordData && root.recordData.images)
                                      ? root.recordData.images.length > 0 : false)
                            spacing: 8

                            Repeater {
                                model: (root.recordData && root.recordData.images)
                                       ? root.recordData.images : []

                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.preferredWidth: 64
                                    Layout.preferredHeight: 64
                                    radius: T.Theme.radiusSmall
                                    color: T.Theme.fillTertiary
                                    border.width: 1
                                    border.color: T.Theme.separator
                                    clip: true

                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        source: modelData
                                        sourceSize: Qt.size(128, 128)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }

                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: Qt.openUrlExternally(modelData)
                                    }
                                }
                            }

                            Item { Layout.fillWidth: true }
                        }
                    }
                }

                // 处理记录 / 回复
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.ceil(commentsColumn.implicitHeight + 24)
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgCard
                    border.width: 1
                    border.color: T.Theme.separator

                    ColumnLayout {
                        id: commentsColumn
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 8

                        Text {
                            text: "处理记录"
                            color: T.Theme.textSecondary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            font.weight: T.Theme.fontWeightMedium
                            renderType: Text.QtRendering
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: !root.recordData || !root.recordData.comments
                                     || root.recordData.comments.length === 0
                            text: "暂无回复，点击右上角刷新按钮查看最新处理情况"
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                            renderType: Text.QtRendering
                        }

                        Repeater {
                            model: (root.recordData && root.recordData.comments)
                                   ? root.recordData.comments : []

                            delegate: Rectangle {
                                id: commentCard
                                required property var modelData
                                required property int index

                                Layout.fillWidth: true
                                Layout.preferredHeight: commentColumn.implicitHeight + 16
                                radius: T.Theme.radiusSmall
                                color: T.Theme.fillTertiary

                                ColumnLayout {
                                    id: commentColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 8
                                    spacing: 4

                                    RowLayout {
                                        spacing: 6

                                        Text {
                                            text: root.commentSourceText(commentCard.modelData.source)
                                            color: commentCard.modelData.source === "user"
                                                   ? T.Theme.accent : T.Theme.textSecondary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            font.weight: T.Theme.fontWeightMedium
                                            renderType: Text.QtRendering
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            horizontalAlignment: Text.AlignRight
                                            text: root.formatTime(commentCard.modelData.createdAt)
                                            color: T.Theme.textTertiary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            renderType: Text.QtRendering
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        visible: (commentCard.modelData.body || "") !== ""
                                        text: commentCard.modelData.body || ""
                                        color: T.Theme.textPrimary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeMedium
                                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                        textFormat: Text.PlainText
                                        renderType: Text.QtRendering
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        visible: (commentCard.modelData.images
                                                  ? commentCard.modelData.images.length > 0 : false)
                                        spacing: 6

                                        Repeater {
                                            model: commentCard.modelData.images || []

                                            delegate: Rectangle {
                                                required property var modelData
                                                Layout.preferredWidth: 56
                                                Layout.preferredHeight: 56
                                                radius: T.Theme.radiusSmall
                                                color: T.Theme.bgCard
                                                border.width: 1
                                                border.color: T.Theme.separator
                                                clip: true

                                                Image {
                                                    anchors.fill: parent
                                                    anchors.margins: 1
                                                    source: modelData
                                                    sourceSize: Qt.size(112, 112)
                                                    fillMode: Image.PreserveAspectCrop
                                                    asynchronous: true
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: Qt.openUrlExternally(modelData)
                                                }
                                            }
                                        }

                                        Item { Layout.fillWidth: true }
                                    }
                                }
                            }
                        }
                    }
                }

                // 追加内容（可展开列表）
                Rectangle {
                    id: appendCard
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.ceil(appendHeader.height + appendBody.height)
                    radius: T.Theme.radiusMedium
                    color: T.Theme.bgCard
                    border.width: 1
                    border.color: T.Theme.separator

                    Item {
                        id: appendHeader
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 44

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: root.canAppend(root.recordData)
                                         ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (root.canAppend(root.recordData))
                                    root.appendExpanded = !root.appendExpanded
                            }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 6
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                text: "追加内容"
                                color: T.Theme.textPrimary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.weight: T.Theme.fontWeightMedium
                                renderType: Text.QtRendering
                            }

                            Text {
                                visible: !root.canAppend(root.recordData)
                                text: root.recordData && root.recordData.locked
                                      ? "已锁定，无法追加" : "已关闭，无法追加"
                                color: T.Theme.textTertiary
                                font.family: T.Theme.fontPrimary
                                font.pixelSize: T.Theme.fontSizeSmall
                                renderType: Text.QtRendering
                            }

                            IconButton {
                                visible: root.canAppend(root.recordData)
                                         && root.appendExpanded
                                         && root.appendText.trim().length > 0
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                                iconSource: "qrc:/ico/image-add-line.svg"
                                iconSize: 15
                                tooltipText: "添加截图"
                                enabled: root.appendImages.length < 3 && !root.appending
                                onClicked: root.openImagePicker("append")
                            }

                            IconButton {
                                visible: root.canAppend(root.recordData)
                                         && root.appendExpanded
                                         && root.appendText.trim().length > 0
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                                iconSource: "qrc:/ico/check.svg"
                                iconSize: 15
                                iconColor: root.appending ? T.Theme.textTertiary : T.Theme.accent
                                tooltipText: "提交"
                                enabled: !root.appending
                                onClicked: root.doAppend()
                            }

                            IconButton {
                                visible: root.canAppend(root.recordData)
                                         && !(root.appendExpanded
                                              && root.appendText.trim().length > 0)
                                Layout.preferredWidth: 28
                                Layout.preferredHeight: 28
                                iconSource: "qrc:/ico/chevron-down.svg"
                                iconSize: 14
                                tooltipText: root.appendExpanded ? "收起" : "展开"
                                onClicked: root.appendExpanded = !root.appendExpanded
                            }
                        }
                    }

                    Item {
                        id: appendBody
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: appendHeader.bottom
                        height: root.appendProgress * (appendBodyColumn.implicitHeight + 12)
                        opacity: root.appendProgress
                        clip: true

                        ColumnLayout {
                            id: appendBodyColumn
                            x: 12
                            width: parent.width - 24
                            spacing: 6

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: Math.max(84, appendArea.contentHeight + 22)
                                radius: T.Theme.radiusMedium
                                color: T.Theme.fillTertiary
                                border.width: appendArea.activeFocus ? 2 : 1
                                border.color: appendArea.activeFocus
                                              ? T.Theme.accent : T.Theme.separator

                                TextArea {
                                    id: appendArea
                                    ContextMenu.menu: TextContextMenu { editor: appendArea }
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    anchors.topMargin: 8
                                    wrapMode: TextEdit.Wrap
                                    placeholderText: "补充说明、复现信息或后续进展...\n支持拖动或粘贴（Ctrl+V）添加截图"
                                    placeholderTextColor: T.Theme.textTertiary
                                    color: T.Theme.textPrimary
                                    selectionColor: T.Theme.accent
                                    selectedTextColor: T.Theme.textOnAccent
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    onTextChanged: {
                                        if (text.length > 2000) {
                                            var trimmed = text.substring(0, 2000)
                                            text = trimmed
                                            return
                                        }
                                        if (root.appendText !== text)
                                            root.appendText = text
                                    }
                                    Keys.onPressed: (event) => {
                                        if ((event.modifiers & Qt.ControlModifier)
                                                && event.key === Qt.Key_V) {
                                            if (root.pasteClipboardImage("append")) {
                                                event.accepted = true
                                                return
                                            }
                                        }
                                    }
                                    background: Item {}
                                }

                                DropArea {
                                    anchors.fill: parent
                                    onEntered: (drag) => {
                                        if (drag.hasUrls)
                                            drag.accept(Qt.CopyAction)
                                    }
                                    onDropped: (drop) => {
                                        if (drop.hasUrls) {
                                            root.handleDrop(drop, "append")
                                            drop.accept(Qt.CopyAction)
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                visible: root.appendImages.length > 0
                                spacing: 8

                                Repeater {
                                    model: root.appendImages

                                    delegate: Item {
                                        id: appendThumb
                                        required property var modelData
                                        required property int index

                                        Layout.preferredWidth: 54
                                        Layout.preferredHeight: 54

                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.rightMargin: 2
                                            anchors.topMargin: 2
                                            radius: T.Theme.radiusSmall
                                            color: T.Theme.bgCard
                                            border.width: 1
                                            border.color: T.Theme.separator
                                            clip: true

                                            Image {
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                source: Feedback.localFileUrl(appendThumb.modelData)
                                                sourceSize: Qt.size(104, 104)
                                                fillMode: Image.PreserveAspectCrop
                                                asynchronous: true
                                            }
                                        }

                                        IconButton {
                                            anchors.right: parent.right
                                            anchors.top: parent.top
                                            width: 18
                                            height: 18
                                            iconSource: "qrc:/ico/win-close.svg"
                                            iconSize: 8
                                            washBackground: false
                                            iconColor: T.Theme.textPrimary
                                            onClicked: root.removeImage("append", appendThumb.index)
                                        }
                                    }
                                }

                                Item { Layout.fillWidth: true }
                            }
                        }
                    }
                }

                Item { Layout.preferredHeight: 8 }
            }
        }
    }

    // ================= 添加诊断数据多选弹窗 =================
    Popup {
        id: diagPopup
        parent: Overlay.overlay
        width: 320
        height: Math.min(380, diagColumn.implicitHeight + 40)
        modal: true
        focus: true
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        // 动画偏移量与居中绑定分离，避免高度首次计算延迟导致弹窗位置偏下
        property real slideOffset: 0

        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: (parent ? Math.round((parent.height - height) / 2) : 0) + slideOffset

        enter: Transition {
            NumberAnimation {
                property: "slideOffset"
                from: diagPopup.parent ? diagPopup.parent.height : 0
                to: 0
                duration: 220
                easing.type: Easing.OutCubic
            }
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 160 }
        }
        exit: Transition {
            NumberAnimation {
                property: "slideOffset"
                to: diagPopup.parent ? diagPopup.parent.height : 0
                duration: 200
                easing.type: Easing.InCubic
            }
            NumberAnimation { property: "opacity"; to: 0.0; duration: 160 }
        }

        Overlay.modal: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        contentItem: Item {
            ColumnLayout {
                id: diagColumn
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                anchors.topMargin: 10
                anchors.bottomMargin: 14
                spacing: 8

                RowLayout {
                    spacing: 4

                    IconButton {
                        Layout.preferredWidth: 26
                        Layout.preferredHeight: 26
                        iconSource: "qrc:/ico/back.svg"
                        iconSize: 14
                        pressScale: 0.96
                        onClicked: diagPopup.close()
                    }

                    Text {
                        Layout.alignment: Qt.AlignVCenter
                        text: "添加诊断数据"
                        color: T.Theme.textPrimary
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeLarge
                        font.weight: T.Theme.fontWeightSemibold
                        renderType: Text.QtRendering
                    }

                    Item { Layout.fillWidth: true }

                    AppButton {
                        primary: true
                        text: "完成"
                        onClicked: diagPopup.close()
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded
                    background: Item {}

                    Column {
                        width: parent.width
                        spacing: 4

                        Repeater {
                            model: root.batteryDevices

                            delegate: Rectangle {
                                id: deviceOption
                                required property var modelData
                                required property int index
                                readonly property bool selected: root.selectedDeviceIds.indexOf(modelData.id) >= 0

                                width: parent.width
                                height: 40
                                radius: T.Theme.radiusSmall
                                color: optionMouse.containsMouse ? T.Theme.fillTertiary : "transparent"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    spacing: 8

                                    Rectangle {
                                        Layout.preferredWidth: 14
                                        Layout.preferredHeight: 14
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: 4
                                        color: deviceOption.selected ? T.Theme.accent : "transparent"
                                        border.width: 1
                                        border.color: deviceOption.selected
                                                      ? T.Theme.accent : T.Theme.separatorOpaque

                                        Image {
                                            anchors.fill: parent
                                            anchors.margins: 2
                                            source: "qrc:/ico/check.svg"
                                            sourceSize: Qt.size(10, 10)
                                            fillMode: Image.PreserveAspectFit
                                            visible: deviceOption.selected
                                        }
                                    }

                                    Column {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 1

                                        Text {
                                            width: parent.width
                                            text: deviceOption.modelData.name || ""
                                            color: T.Theme.textPrimary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeMedium
                                            elide: Text.ElideRight
                                            renderType: Text.QtRendering
                                        }

                                        Text {
                                            width: parent.width
                                            text: root.batteryDeviceMeta(deviceOption.modelData)
                                            color: T.Theme.textTertiary
                                            font.family: T.Theme.fontPrimary
                                            font.pixelSize: T.Theme.fontSizeSmall
                                            elide: Text.ElideRight
                                            renderType: Text.QtRendering
                                        }
                                    }
                                }

                                MouseArea {
                                    id: optionMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.toggleDevice(deviceOption.modelData.id)
                                }
                            }
                        }

                        Text {
                            width: parent.width
                            visible: root.batteryDevices.length === 0
                            topPadding: 6
                            text: "未检测到电量助手设备"
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeSmall
                            renderType: Text.QtRendering
                        }

                        Rectangle {
                            width: parent.width
                            height: 40
                            radius: T.Theme.radiusSmall
                            color: allMouse.containsMouse ? T.Theme.fillTertiary : "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 14
                                    Layout.preferredHeight: 14
                                    Layout.alignment: Qt.AlignVCenter
                                    radius: 4
                                    color: root.diagnosticAllDevices ? T.Theme.accent : "transparent"
                                    border.width: 1
                                    border.color: root.diagnosticAllDevices
                                                  ? T.Theme.accent : T.Theme.separatorOpaque

                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: 2
                                        source: "qrc:/ico/check.svg"
                                        sourceSize: Qt.size(10, 10)
                                        fillMode: Image.PreserveAspectFit
                                        visible: root.diagnosticAllDevices
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: "没有我的设备"
                                    color: T.Theme.textPrimary
                                    font.family: T.Theme.fontPrimary
                                    font.pixelSize: T.Theme.fontSizeMedium
                                    elide: Text.ElideRight
                                    renderType: Text.QtRendering
                                }
                            }

                            MouseArea {
                                id: allMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.toggleAllDevices()
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "可不选；选择“没有我的设备”将附带全部设备诊断数据。"
                    color: T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    renderType: Text.QtRendering
                }
            }
        }
    }

    // ================= 确认对话框 =================
    Dialog {
        id: confirmDialog
        parent: Overlay.overlay
        width: 340
        height: 186
        modal: true
        focus: true
        padding: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0

        Overlay.modal: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        header: Item {
            implicitHeight: 44

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                text: root.pendingConfirmAction === "clear" ? "清空反馈记录" : "清除反馈记录"
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeLarge
                font.weight: T.Theme.fontWeightSemibold
                renderType: Text.QtRendering
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.bottomMargin: 16
                spacing: 14

                Text {
                    Layout.fillWidth: true
                    text: root.pendingConfirmAction === "clear"
                          ? "将清除本机所有反馈记录，不会删除 GitHub 上已提交的 Issue。"
                          : "将清除这条本地反馈记录，不会删除 GitHub 上已提交的 Issue。"
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    renderType: Text.QtRendering
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }

                    AppButton {
                        text: "取消"
                        onClicked: confirmDialog.close()
                    }

                    AppButton {
                        primary: true
                        text: "确定"
                        onClicked: root.confirmDelete()
                    }
                }
            }
        }
    }

    FileDialog {
        id: imageDialog
        title: "选择截图"
        fileMode: FileDialog.OpenFiles
        nameFilters: ["图片 (*.png *.jpg *.jpeg *.webp *.gif)"]
        property string target: "compose"
        onAccepted: {
            var paths = []
            for (var i = 0; i < selectedFiles.length; ++i)
                paths.push(Feedback.localPathFromUrl(selectedFiles[i].toString()))
            root.addImages(paths, target)
        }
    }

    AppToast {
        id: toast
    }
}
