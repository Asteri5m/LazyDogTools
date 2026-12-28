import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "../components" as C

// 音频助手首页：关联任务管理（现代卡片列表风格）
Item {
    id: root

    property int selectedIndex: -1
    // 每次刷新递增，用于驱动非列表区域（如按钮文案）的绑定更新
    property int listRevision: 0
    // 每次自动切换折算节省的手动操作时间（秒）
    readonly property int savedSecondsPerSwitch: 3
    readonly property bool selectedTagged: {
        root.listRevision
        if (root.selectedIndex < 0)
            return false
        var tag = AudioHelper.relatedTag(root.selectedIndex)
        return tag === "游戏" || tag === "影音"
    }
    readonly property real pixelSnapDpr: Screen.devicePixelRatio
    // 是否有对话框打开（窗口据此决定关闭后是否保留）
    readonly property bool dialogOpen: addDialog.visible || deviceDialog.visible || tagDialog.visible
    // 首次打开先显示骨架屏，后台预加载任务图标后再切换为正式列表
    property bool loadingTasks: true
    property bool tasksLoaded: false
    property bool loadPending: false

    // 待添加的临时数据
    property string pendingTaskName: ""
    property string pendingTaskPath: ""
    property string pendingType: ""

    // 添加对话框状态
    property int addTab: 0
    property string searchText: ""
    property bool searchExpanded: false
    // 搜索区域宽度：折叠为按钮宽度，展开为搜索框宽度
    property real searchBoxWidth: searchExpanded ? 270 : 32
    property var allProcessItems: []
    property var allWindowItems: []
    property var processListModel: []
    property var windowListModel: []

    Behavior on searchBoxWidth {
        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
    }

    // 搜索关键字变化时重新过滤列表
    onSearchTextChanged: root.applyFilter(false)

    // 列表数据模型（原地增量更新，避免刷新时列表跳回顶部）
    ListModel {
        id: taskModel
    }

    function formatSavedTime(seconds) {
        if (seconds < 60)
            return seconds + "秒"
        var minutes = Math.floor(seconds / 60)
        if (minutes < 60) {
            var remSeconds = seconds % 60
            return remSeconds > 0 ? minutes + "分" + remSeconds + "秒"
                                  : minutes + "分钟"
        }
        var hours = Math.floor(minutes / 60)
        var remMinutes = minutes % 60
        if (hours < 24)
            return remMinutes > 0 ? hours + "小时" + remMinutes + "分钟"
                                  : hours + "小时"
        var days = Math.floor(hours / 24)
        var remHours = hours % 24
        return remHours > 0 ? days + "天" + remHours + "小时"
                            : days + "天"
    }

    // 把滚动列表内容的顶边对齐到物理像素网格：高 DPI（如 125%）下滚动时，
    // 若内容停留在亚像素位置，图标等纹理每帧都会被线性过滤重采样，边缘会“一闪一闪”。
    // 这里只修正滚动方向（垂直）的亚像素偏移，不改变 Flickable 自身的滚动状态。
    function pixelSnapOffset(flickable) {
        if (!flickable)
            return 0
        var dpr = root.pixelSnapDpr > 0 ? root.pixelSnapDpr : 1
        var p = flickable.parent
        var baseY = p ? p.mapToItem(null, flickable.x, flickable.y).y : flickable.y
        // Flickable.contentY 恒等于 -contentItem.y
        var top = (baseY - flickable.contentY) * dpr
        return (Math.round(top) - top) / dpr
    }

    // 从 AudioHelper 读取当前关联列表并同步到模型
    function refreshTaskList() {
        var count = AudioHelper.relatedCount()
        for (var i = 0; i < count; ++i) {
            var item = {
                name: AudioHelper.relatedName(i),
                deviceName: AudioHelper.relatedDeviceName(i),
                tag: AudioHelper.relatedTag(i),
                sourceType: AudioHelper.relatedType(i),
                iconSource: AudioHelper.relatedIconSource(i)
            }
            if (i < taskModel.count)
                taskModel.set(i, item)
            else
                taskModel.append(item)
        }
        while (taskModel.count > count)
            taskModel.remove(taskModel.count - 1)

        listRevision++
        if (selectedIndex >= count)
            selectedIndex = -1
    }

    function ensureTaskListLoaded() {
        if (root.tasksLoaded || root.loadPending)
            return
        root.loadPending = true
        root.loadingTasks = true
        loadDelayTimer.restart()
    }

    Timer {
        id: loadDelayTimer
        interval: 50
        repeat: false
        onTriggered: {
            // 先让骨架屏完成首帧渲染，再在后台预加载任务图标
            AudioHelper.prepareTaskListAsync(Math.max(20, Math.round(20 * root.pixelSnapDpr)))
        }
    }

    Component.onCompleted: {
        if (root.Window.window && root.Window.window.visible)
            root.ensureTaskListLoaded()
    }

    Connections {
        target: AudioHelper
        function onRelatedListChanged() {
            if (root.tasksLoaded)
                root.refreshTaskList()
        }
        function onTaskListPrepared() {
            root.loadPending = false
            root.refreshTaskList()
            root.loadingTasks = false
            root.tasksLoaded = true
        }
        function onConfigChanged(key, value) {
            if (key === "过滤系统项" || key === "过滤重复项")
                root.applyTaskMonitorFilters()
        }
    }

    Connections {
        target: TaskMonitor
        function onUpdated() {
            root.reloadTaskMonitorData()
        }
    }

    // ===== 添加对话框辅助函数 =====
    function resetPendingTask() {
        pendingTaskName = ""
        pendingTaskPath = ""
        pendingType = ""
    }

    function setPendingTask(name, path, type) {
        pendingTaskName = name
        pendingTaskPath = path
        pendingType = type
    }

    function openAddDialog() {
        root.addTab = 0
        addSegmented.currentIndex = 0
        root.searchText = ""
        root.searchExpanded = false
        root.resetPendingTask()
        processList.currentIndex = -1
        windowList.currentIndex = -1
        diskBrowser.reset()
        if (!modalBlocker.visible)
            modalBlocker.open()
        addDialog.open()
    }

    // 将偏好设置中的过滤项应用到 TaskMonitor
    function applyTaskMonitorFilters() {
        TaskMonitor.configureFilters(AudioHelper.queryConfig("过滤系统项") === "true",
                                     AudioHelper.queryConfig("过滤重复项") === "true")
    }

    function switchAddTab(index) {
        if (root.addTab === index) return
        root.clearSearchFocus()
        root.addTab = index
        addSegmented.currentIndex = index
        root.resetPendingTask()
        processList.currentIndex = -1
        windowList.currentIndex = -1
        diskBrowser.cancelEditPath()
        diskBrowser.clearSelection()
        if (index === 2) {
            root.searchExpanded = false
            root.searchText = ""
        }
    }

    function openSearch() {
        root.searchExpanded = true
        Qt.callLater(function() {
            searchField.forceActiveFocus()
        })
    }

    function closeSearch() {
        root.searchText = ""
        root.searchExpanded = false
        searchField.focus = false
    }

    // 点击其他区域时取消搜索框聚焦（不收起搜索框）并退出磁盘路径编辑
    function clearSearchFocus() {
        if (searchField.activeFocus)
            searchField.focus = false
        diskBrowser.cancelEditPath()
    }

    function reloadTaskMonitorData() {
        var pItems = []
        var pNames = TaskMonitor.processNames()
        var pPaths = TaskMonitor.processPaths()
        for (var i = 0; i < pNames.length; ++i)
            pItems.push({ name: pNames[i], path: pPaths[i] || "" })

        var wItems = []
        var wNames = TaskMonitor.windowNames()
        var wPaths = TaskMonitor.windowPaths()
        for (var j = 0; j < wNames.length; ++j)
            wItems.push({ name: wNames[j], path: wPaths[j] || "" })

        root.allProcessItems = pItems
        root.allWindowItems = wItems
        root.applyFilter(true)
    }

    function filterItems(items, query) {
        if (query === "") return items
        var result = []
        for (var i = 0; i < items.length; ++i) {
            var item = items[i]
            if (item.name.toLowerCase().indexOf(query) >= 0
                    || item.path.toLowerCase().indexOf(query) >= 0)
                result.push(item)
        }
        return result
    }

    // 按搜索关键字过滤进程/窗口列表；preserveSelection 为 true 时尝试按路径保持选中项
    function applyFilter(preserveSelection) {
        var query = root.searchText.trim().toLowerCase()
        root.processListModel = root.filterItems(root.allProcessItems, query)
        root.windowListModel = root.filterItems(root.allWindowItems, query)
        processList.currentIndex = -1
        windowList.currentIndex = -1

        if (!preserveSelection) {
            if (root.pendingType === "进程" || root.pendingType === "窗口")
                root.resetPendingTask()
            return
        }

        if (root.pendingType !== "进程" && root.pendingType !== "窗口")
            return

        var list = root.pendingType === "进程" ? root.processListModel : root.windowListModel
        for (var i = 0; i < list.length; ++i) {
            if (list[i].path === root.pendingTaskPath) {
                if (root.pendingType === "进程")
                    processList.currentIndex = i
                else
                    windowList.currentIndex = i
                return
            }
        }
        root.resetPendingTask()
    }

    function confirmAdd() {
        if (root.pendingTaskPath === "") return
        if (AudioHelper.isDuplicate(root.pendingTaskPath)) {
            duplicateToast.showToast("该选项已经在任务列表中，无法重复添加！")
            return
        }
        deviceDialog.mode = "add"
        deviceDialog.open()
    }

    // 页面背景表面
    Rectangle {
        anchors.fill: parent
        color: T.Theme.bgSurface
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: T.Theme.marginMedium
        spacing: T.Theme.marginMedium

        // 顶部标题 + 操作按钮
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            RowLayout {
                Layout.alignment: Qt.AlignVCenter
                spacing: 10

                Text {
                    Layout.alignment: Qt.AlignVCenter
                    text: root.loadingTasks
                          ? "数据加载中"
                          : (taskModel.count === 0 ? "暂无任务" : taskModel.count + "条任务")
                    color: T.Theme.textPrimary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.weight: T.Theme.fontWeightSemibold
                    renderType: Text.QtRendering
                }

                Text {
                    Layout.alignment: Qt.AlignVCenter
                    visible: !root.loadingTasks && AudioHelper.autoSwitchCount > 0
                    text: "已自动切换" + AudioHelper.autoSwitchCount + "次，节约"
                          + root.formatSavedTime(AudioHelper.autoSwitchCount
                                                 * root.savedSecondsPerSwitch)
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.pixelSize: T.Theme.fontSizeSmall
                    elide: Text.ElideRight
                    renderType: Text.QtRendering
                }
            }

            Item { Layout.fillWidth: true }

            C.IconButton {
                iconSource: "qrc:/ico/add-line.svg"
                iconSize: 17
                tooltipText: "添加任务"
                hoverScale: 1.08
                pressScale: 0.96
                enabled: !root.loadingTasks
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                onClicked: openAddDialog()
            }
            C.IconButton {
                iconSource: "qrc:/ico/delete-bin-line.svg"
                iconSize: 17
                hoverIconColor: T.Theme.danger
                tooltipText: "删除任务"
                hoverScale: 1.08
                pressScale: 0.96
                enabled: !root.loadingTasks && root.selectedIndex >= 0
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                onClicked: deleteSelected()
            }
            C.IconButton {
                iconSource: "qrc:/ico/exchange-line.svg"
                iconSize: 17
                tooltipText: "修改设备"
                hoverScale: 1.08
                pressScale: 0.96
                enabled: !root.loadingTasks && root.selectedIndex >= 0
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                onClicked: changeSelected()
            }
            C.IconButton {
                visible: !root.selectedTagged
                iconSource: "qrc:/ico/pushpin-line.svg"
                iconSize: 17
                tooltipText: "标记场景"
                hoverScale: 1.08
                pressScale: 0.96
                enabled: !root.loadingTasks && root.selectedIndex >= 0
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                onClicked: tagSelected()
            }
            C.IconButton {
                visible: root.selectedTagged
                iconSource: "qrc:/ico/unpin-line.svg"
                iconSize: 17
                tooltipText: "取消标记"
                hoverScale: 1.08
                pressScale: 0.96
                enabled: !root.loadingTasks && root.selectedIndex >= 0
                Layout.preferredWidth: 30
                Layout.preferredHeight: 30
                onClicked: tagSelected()
            }
        }

        // 任务列表卡片
        C.GroupBox {
            Layout.fillWidth: true
            Layout.fillHeight: true

            // 骨架屏：首帧先展示，任务数据和图标在后台加载完成后再替换
            Item {
                visible: root.loadingTasks
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: T.Theme.paddingSmall
                clip: true

                Column {
                    id: skeletonColumn
                    anchors.fill: parent
                    spacing: 6

                    Repeater {
                        model: 8

                        // 与真实任务项保持相同尺寸、内边距和间距
                        delegate: Rectangle {
                            width: skeletonColumn.width
                            height: 52
                            radius: T.Theme.radiusLarge - T.Theme.paddingSmall
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 8
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    Layout.alignment: Qt.AlignVCenter
                                    radius: T.Theme.radiusSmall
                                    color: T.Theme.fillSecondary
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 1

                                    Rectangle {
                                        Layout.alignment: Qt.AlignLeft
                                        Layout.preferredWidth: Math.max(60, Math.min(skeletonColumn.width - 220, 220))
                                        Layout.preferredHeight: 14
                                        radius: 5
                                        color: T.Theme.fillSecondary
                                    }
                                    Rectangle {
                                        Layout.alignment: Qt.AlignLeft
                                        Layout.preferredWidth: Math.max(48, Math.min(skeletonColumn.width - 280, 150))
                                        Layout.preferredHeight: 11
                                        radius: 5
                                        color: T.Theme.fillSecondary
                                    }
                                }

                                // 右侧胶囊标签占位：与真实来源标签位置保持一致
                                Rectangle {
                                    Layout.alignment: Qt.AlignVCenter
                                    Layout.rightMargin: 4
                                    Layout.preferredWidth: 48
                                    Layout.preferredHeight: 22
                                    radius: 11
                                    color: T.Theme.fillSecondary
                                }
                            }
                        }
                    }
                }

                SequentialAnimation {
                    running: root.loadingTasks && root.Window.window
                             && root.Window.window.visible
                    loops: Animation.Infinite
                    NumberAnimation {
                        target: skeletonColumn
                        property: "opacity"
                        from: 1.0
                        to: 0.45
                        duration: 650
                        easing.type: Easing.InOutQuad
                    }
                    NumberAnimation {
                        target: skeletonColumn
                        property: "opacity"
                        from: 0.45
                        to: 1.0
                        duration: 650
                        easing.type: Easing.InOutQuad
                    }
                }
            }

            ListView {
                id: taskList
                visible: !root.loadingTasks
                enabled: !root.loadingTasks
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: T.Theme.paddingSmall
                clip: true
                model: taskModel
                spacing: 6
                cacheBuffer: 300
                transform: Translate { y: root.pixelSnapOffset(taskList) }

                // 空状态提示
                Text {
                    visible: taskList.count === 0
                    anchors.centerIn: parent
                    text: "暂无关联任务\n点击右上角「添加」创建第一条关联规则"
                    horizontalAlignment: Text.AlignHCenter
                    color: T.Theme.textTertiary
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                }

                delegate: Rectangle {
                    width: taskList.width
                    height: 52
                    radius: T.Theme.radiusLarge - T.Theme.paddingSmall
                    color: root.selectedIndex === index
                           ? Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b,
                                     T.Theme.isDark ? 0.22 : 0.12)
                           : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 10

                        // 真实图标（程序/文件夹/文件），24x24 圆角背景卡片
                        // 不使用 layer + DropShadow：避免列表滚动时逐项离屏渲染
                        // 以及图层像素对齐差异造成图标相对文本浮动
                        Item {
                            width: 24
                            height: 24
                            Layout.preferredWidth: 24
                            Layout.preferredHeight: 24
                            Layout.alignment: Qt.AlignVCenter

                            Rectangle {
                                anchors.fill: parent
                                anchors.topMargin: 1
                                anchors.bottomMargin: -1
                                radius: T.Theme.radiusSmall
                                color: T.Theme.isDark ? "#1E000000" : "#12000000"
                            }

                            Rectangle {
                                id: iconCard
                                anchors.fill: parent
                                radius: T.Theme.radiusSmall
                                color: T.Theme.bgCard

                                Image {
                                    anchors.fill: parent
                                    anchors.margins: 2
                                    source: iconSource
                                    sourceSize: Qt.size(20, 20)
                                    fillMode: Image.PreserveAspectFit
                                    smooth: true
                                }
                            }
                        }

                        // 名称 + 设备
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 1
                            Text {
                                text: name
                                color: T.Theme.textPrimary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.family: T.Theme.fontPrimary
                                font.weight: T.Theme.fontWeightMedium
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
                                Layout.fillWidth: true
                            }
                            Text {
                                text: deviceName
                                color: T.Theme.textSecondary
                                font.pixelSize: T.Theme.fontSizeSmall
                                font.family: T.Theme.fontPrimary
                                font.weight: T.Theme.fontWeightRegular
                                elide: Text.ElideRight
                                renderType: Text.QtRendering
                                Layout.fillWidth: true
                            }
                        }

                        // 场景标签（游戏/影音，可选）
                        Loader {
                            active: tag !== ""
                            sourceComponent: tagChip
                            Layout.rightMargin: 2
                            Layout.alignment: Qt.AlignVCenter
                            property string tagText: tag
                        }

                        // 来源标签（进程/窗口/文件夹/文件）
                        Loader {
                            active: sourceType !== ""
                            sourceComponent: tagChip
                            Layout.rightMargin: 4
                            Layout.alignment: Qt.AlignVCenter
                            property string tagText: sourceType
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.selectedIndex = index
                    }
                }
            }
        }
    }

    // ===== 辅助函数 =====
    // 标签图标（来源类型 / 场景标签）
    function tagIcon(text) {
        switch (text) {
        case "进程": return "qrc:/ico/terminal.svg"
        case "窗口": return "qrc:/ico/window.svg"
        case "文件夹": return "qrc:/ico/folder.svg"
        case "文件": return "qrc:/ico/file.svg"
        case "游戏": return "qrc:/ico/gamepad.svg"
        case "影音": return "qrc:/ico/headphone.svg"
        default: return "qrc:/ico/todo.svg"
        }
    }

    // 标签背景色（适配深浅色）
    function tagChipColor(text) {
        var dark = T.Theme.isDark
        switch (text) {
        case "进程": return dark ? "#1A2A44" : "#E3F2FD"
        case "窗口": return dark ? "#1A2F24" : "#E8F5E9"
        case "文件夹": return dark ? "#3A2E14" : "#FFF8E1"
        case "文件": return dark ? "#2F1E33" : "#F3E5F5"
        case "游戏": return dark ? "#3A1E28" : "#FCE4EC"
        case "影音": return dark ? "#3A2614" : "#FFF3E0"
        default: return T.Theme.fillSecondary
        }
    }

    function tagButtonText() {
        if (root.selectedIndex < 0) return "标记场景"
        var tag = AudioHelper.relatedTag(root.selectedIndex)
        return (tag === "游戏" || tag === "影音") ? "取消标记" : "标记场景"
    }

    function deleteSelected() {
        if (root.selectedIndex < 0) return
        AudioHelper.removeRelated(root.selectedIndex)
        root.selectedIndex = -1
    }

    function changeSelected() {
        if (root.selectedIndex < 0) return
        deviceDialog.mode = "change"
        deviceDialog.open()
    }

    function tagSelected() {
        if (root.selectedIndex < 0) return
        var tag = AudioHelper.relatedTag(root.selectedIndex)
        if (tag === "游戏" || tag === "影音") {
            AudioHelper.setRelatedTag(root.selectedIndex, "")
        } else {
            tagDialog.open()
        }
    }

    // 标签胶囊（图标 + 文字），用于来源标签与场景标签
    Component {
        id: tagChip
        Rectangle {
            height: 22
            radius: 11
            color: tagChipColor(tagText)
            implicitWidth: row.implicitWidth

            Row {
                id: row
                anchors.centerIn: parent
                spacing: 4
                leftPadding: 8
                rightPadding: 8

                Item {
                    width: 12
                    height: 12
                    anchors.verticalCenter: parent.verticalCenter

                    Image {
                        id: tagIconImage
                        anchors.fill: parent
                        source: tagIcon(tagText)
                        sourceSize: Qt.size(12, 12)
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }

                    ColorOverlay {
                        anchors.fill: parent
                        source: tagIconImage
                        color: T.Theme.textSecondary
                    }
                }
                Text {
                    text: tagText
                    font.pixelSize: T.Theme.fontSizeSmall
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    color: T.Theme.textSecondary
                    renderType: Text.QtRendering
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }

    // 添加列表项委托（进程 / 窗口共用）
    component TaskListItem: Rectangle {
        id: item
        property var itemData
        property bool selected: false
        signal activated()

        width: ListView.view ? ListView.view.width : 0
        height: 46
        radius: T.Theme.radiusSmall
        color: selected
               ? Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b,
                         T.Theme.isDark ? 0.22 : 0.12)
               : mouseArea.containsMouse ? T.Theme.fillSecondary : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            // 真实程序图标
            Rectangle {
                width: 24
                height: 24
                radius: T.Theme.radiusSmall
                color: T.Theme.bgCard
                Layout.alignment: Qt.AlignVCenter

                Image {
                    anchors.fill: parent
                    anchors.margins: 2
                    source: (item.itemData && item.itemData.path)
                            ? "image://icon/" + item.itemData.path : ""
                    sourceSize: Qt.size(20, 20)
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: 1

                Text {
                    Layout.fillWidth: true
                    text: item.itemData ? item.itemData.name : ""
                    color: item.selected ? T.Theme.accent : T.Theme.textPrimary
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.family: T.Theme.fontPrimary
                    font.weight: item.selected ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                    elide: Text.ElideRight
                    renderType: Text.QtRendering
                }
                Text {
                    Layout.fillWidth: true
                    text: item.itemData ? item.itemData.path : ""
                    color: T.Theme.textTertiary
                    font.pixelSize: T.Theme.fontSizeSmall
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    elide: Text.ElideMiddle
                    renderType: Text.QtRendering
                }
            }

            // 选中对勾
            Item {
                width: 14
                height: 14
                visible: item.selected
                Layout.alignment: Qt.AlignVCenter

                Image {
                    id: itemCheckImage
                    anchors.fill: parent
                    source: "qrc:/ico/check.svg"
                    sourceSize.width: 14
                    sourceSize.height: 14
                    fillMode: Image.PreserveAspectFit
                    visible: false
                }
                ColorOverlay {
                    anchors.fill: parent
                    source: itemCheckImage
                    color: T.Theme.accent
                }
            }
        }

        MouseArea {
            id: mouseArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: item.activated()
        }
    }

    // ===== 添加对话框的自定义模态遮罩 =====
    // 用于拦截对底层界面的点击，并在点击外部时触发提示微交互
    Popup {
        id: modalBlocker
        parent: Overlay.overlay
        x: 0
        y: 0
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        padding: 0
        modal: false
        focus: false
        closePolicy: Popup.NoAutoClose
        background: Item {}

        contentItem: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onPressed: {
                    root.clearSearchFocus()
                    addDialog.showModalHint()
                }
            }
        }
    }

    // ===== 添加关联项对话框 =====
    Dialog {
        id: addDialog
        width: 520
        // 父窗口最小高度 560、标题栏高度 32：在标题栏下方区域内居中，
        // 最小尺寸时上下各留 4px（高度 = 560 - 32 - 8）
        height: 520
        modal: false
        focus: true
        padding: 0
        title: ""
        closePolicy: Popup.CloseOnEscape
        parent: Overlay.overlay

        property real centerX: parent ? (parent.width - width) / 2 : 0
        // 避开顶部标题栏，在标题栏下方区域垂直居中
        property real centerY: parent ? (parent.height + T.Theme.titlebarHeight - height) / 2 : 0
        property real shakeOffset: 0
        x: centerX + shakeOffset
        y: centerY

        function showModalHint() {
            modalHintAnim.restart()
        }

        // 点击模态遮罩时的提示微交互：对话框水平轻抖
        SequentialAnimation {
            id: modalHintAnim
            NumberAnimation { target: addDialog; property: "shakeOffset"; to: 8; duration: 45; easing.type: Easing.OutQuad }
            NumberAnimation { target: addDialog; property: "shakeOffset"; to: -8; duration: 65; easing.type: Easing.InOutQuad }
            NumberAnimation { target: addDialog; property: "shakeOffset"; to: 5; duration: 55; easing.type: Easing.InOutQuad }
            NumberAnimation { target: addDialog; property: "shakeOffset"; to: -3; duration: 45; easing.type: Easing.InOutQuad }
            NumberAnimation { target: addDialog; property: "shakeOffset"; to: 0; duration: 40; easing.type: Easing.OutQuad }
        }

        // 入场 / 出场：由底部滑入滑出
        enter: Transition {
            NumberAnimation {
                property: "y"
                from: addDialog.parent ? addDialog.parent.height : 0
                to: addDialog.centerY
                duration: 260
                easing.type: Easing.OutCubic
            }
        }
        exit: Transition {
            NumberAnimation {
                property: "y"
                to: addDialog.parent ? addDialog.parent.height : 0
                duration: 200
                easing.type: Easing.InCubic
            }
        }

        onAboutToShow: {
            root.resetPendingTask()
            diskBrowser.reset()
            processList.currentIndex = -1
            windowList.currentIndex = -1
            root.applyTaskMonitorFilters()
            TaskMonitor.refresh()
        }
        onClosed: {
            modalBlocker.close()
            root.resetPendingTask()
            root.searchExpanded = false
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator

            // 点击对话框空白区域取消搜索框聚焦
            MouseArea {
                anchors.fill: parent
                onPressed: root.clearSearchFocus()
            }
        }

        header: Item {
            // 顶部控件高 32，上下各留 6px，与底部预览行边距保持一致
            implicitHeight: 44

            // 点击标题栏空白区域取消搜索框聚焦
            MouseArea {
                anchors.fill: parent
                onPressed: root.clearSearchFocus()
            }

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                height: 32
                spacing: 4

                // 返回按钮
                C.IconButton {
                    iconSource: "qrc:/ico/back.svg"
                    iconSize: 16
                    hoverScale: 1.1
                    pressScale: 0.96
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 32
                    onClicked: addDialog.reject()
                }

                // 标题（缩小字号）
                Text {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    text: "添加关联项"
                    color: T.Theme.textPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightSemibold
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }

                // 搜索区域：图标按钮 / 向左滑出的搜索框（仅进程、窗口页显示）
                Item {
                    id: searchArea
                    visible: root.addTab !== 2
                    Layout.preferredWidth: root.searchBoxWidth
                    Layout.preferredHeight: 32
                    Layout.alignment: Qt.AlignVCenter

                    // 折叠态：搜索图标按钮
                    C.IconButton {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 32
                        visible: !root.searchExpanded && root.searchBoxWidth <= 33
                        iconSource: "qrc:/ico/search.svg"
                        iconSize: 16
                        hoverScale: 1.1
                        onClicked: root.openSearch()
                    }

                    // 展开态：搜索框 + 最右侧小圆关闭按钮
                    Rectangle {
                        id: searchBox
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: searchArea.width
                        height: 30
                        radius: T.Theme.radiusMedium
                        color: T.Theme.fillTertiary
                        clip: true
                        visible: root.searchExpanded || root.searchBoxWidth > 33

                        // 点击搜索框空白处保持/恢复聚焦，避免穿透到标题栏空白区域
                        MouseArea {
                            anchors.fill: parent
                            onPressed: searchField.forceActiveFocus()
                        }

                        TextField {
                            id: searchField
                            ContextMenu.menu: C.TextContextMenu { editor: searchField }
                            anchors.left: parent.left
                            anchors.right: closeSearchButton.left
                            anchors.rightMargin: 2
                            anchors.verticalCenter: parent.verticalCenter
                            height: 28
                            leftPadding: 10
                            rightPadding: 2
                            topPadding: 0
                            bottomPadding: 0
                            placeholderText: root.addTab === 0 ? "搜索进程名称或路径..."
                                                           : "搜索窗口标题或程序路径..."
                            placeholderTextColor: T.Theme.textTertiary
                            color: T.Theme.textPrimary
                            selectionColor: T.Theme.accent
                            selectedTextColor: T.Theme.textOnAccent
                            font.family: T.Theme.fontPrimary
                            font.pixelSize: T.Theme.fontSizeMedium
                            verticalAlignment: TextInput.AlignVCenter
                            text: root.searchText
                            onTextEdited: root.searchText = text
                            background: Item {}
                        }

                        C.IconButton {
                            id: closeSearchButton
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22
                            height: 22
                            iconSource: "qrc:/ico/win-close.svg"
                            iconSize: 10
                            washBackground: true
                            backgroundInset: 0
                            cornerRadius: 11
                            onClicked: root.closeSearch()
                        }

                        // 聚焦高亮：内嵌描边，避免边框贴边被裁切
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: T.Theme.radiusMedium - 1
                            color: "transparent"
                            border.width: searchField.activeFocus ? 2 : 0
                            border.color: T.Theme.accent
                            z: 1
                        }
                    }
                }

                // 刷新按钮（添加按钮左侧）
                C.IconButton {
                    visible: root.addTab !== 2
                    Layout.preferredWidth: 32
                    Layout.preferredHeight: 32
                    iconSource: "qrc:/ico/refresh.svg"
                    iconSize: 16
                    hoverRotation: -30
                    clickRotation: -360
                    onClicked: {
                        root.clearSearchFocus()
                        root.applyTaskMonitorFilters()
                        TaskMonitor.refresh()
                    }
                }

                // 添加按钮（标题栏最右侧）
                C.AppButton {
                    Layout.alignment: Qt.AlignVCenter
                    primary: true
                    text: "添加"
                    enabled: root.pendingTaskPath !== ""
                    onClicked: {
                        root.clearSearchFocus()
                        root.confirmAdd()
                    }
                }
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                spacing: 10

                // 分类切换：进程 / 窗口 / 磁盘
                C.SegmentedControl {
                    id: addSegmented
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    options: ["进程", "窗口", "磁盘"]
                    currentIndex: 0
                    onActivated: (index) => root.switchAddTab(index)
                }

                // 列表区域
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: T.Theme.radiusMedium
                    color: T.Theme.fillTertiary
                    clip: true

                    StackLayout {
                        anchors.fill: parent
                        anchors.margins: 4
                        currentIndex: root.addTab

                        // 进程列表
                        ListView {
                            id: processList
                            clip: true
                            spacing: 2
                            cacheBuffer: 200
                            model: root.processListModel
                            transform: Translate { y: root.pixelSnapOffset(processList) }
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                            delegate: TaskListItem {
                                itemData: modelData
                                selected: processList.currentIndex === index
                                onActivated: {
                                    root.clearSearchFocus()
                                    processList.currentIndex = index
                                    root.setPendingTask(modelData.name, modelData.path, "进程")
                                }
                            }
                        }

                        // 窗口列表
                        ListView {
                            id: windowList
                            clip: true
                            spacing: 2
                            cacheBuffer: 200
                            model: root.windowListModel
                            transform: Translate { y: root.pixelSnapOffset(windowList) }
                            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                            delegate: TaskListItem {
                                itemData: modelData
                                selected: windowList.currentIndex === index
                                onActivated: {
                                    root.clearSearchFocus()
                                    windowList.currentIndex = index
                                    root.setPendingTask(modelData.name, modelData.path, "窗口")
                                }
                            }
                        }

                        // 磁盘浏览
                        C.DiskBrowser {
                            id: diskBrowser
                            onItemSelected: (name, path, type) => {
                                root.clearSearchFocus()
                                if (path === "")
                                    root.resetPendingTask()
                                else
                                    root.setPendingTask(name, path, type)
                            }
                            onToastRequested: (message) => {
                                duplicateToast.showToast(message)
                            }
                        }
                    }

                    // 空状态提示
                    Text {
                        anchors.centerIn: parent
                        visible: root.addTab !== 2
                                 && ((root.addTab === 0 && processList.count === 0)
                                     || (root.addTab === 1 && windowList.count === 0))
                        text: root.searchText !== "" ? "未找到匹配项" : "暂无可选任务"
                        color: T.Theme.textTertiary
                        font.pixelSize: T.Theme.fontSizeMedium
                        font.family: T.Theme.fontPrimary
                        font.weight: T.Theme.fontWeightRegular
                    }
                }

                // 当前选中项预览
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 48
                    radius: T.Theme.radiusMedium
                    color: T.Theme.fillTertiary

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Rectangle {
                            width: 24
                            height: 24
                            radius: T.Theme.radiusSmall
                            color: T.Theme.bgCard
                            Layout.alignment: Qt.AlignVCenter

                            Image {
                                anchors.fill: parent
                                anchors.margins: 2
                                source: root.pendingTaskPath !== ""
                                        ? "image://icon/" + root.pendingTaskPath
                                        : "qrc:/ico/todo.svg"
                                sourceSize: Qt.size(20, 20)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 0

                            Text {
                                Layout.fillWidth: true
                                text: root.pendingTaskPath !== "" ? root.pendingTaskName : "未选择任务"
                                color: root.pendingTaskPath !== ""
                                       ? T.Theme.textPrimary : T.Theme.textSecondary
                                font.pixelSize: T.Theme.fontSizeMedium
                                font.family: T.Theme.fontPrimary
                                font.weight: root.pendingTaskPath !== ""
                                             ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.fillWidth: true
                                text: root.pendingTaskPath !== ""
                                      ? root.pendingTaskPath : "从上方列表中选择一个任务项"
                                color: T.Theme.textTertiary
                                font.pixelSize: T.Theme.fontSizeSmall
                                font.family: T.Theme.fontPrimary
                                font.weight: T.Theme.fontWeightRegular
                                elide: Text.ElideMiddle
                            }
                        }

                        Loader {
                            active: root.pendingType !== ""
                            sourceComponent: tagChip
                            Layout.alignment: Qt.AlignVCenter
                            property string tagText: root.pendingType
                        }
                    }
                }
            }
        }
    }

    // ===== 设备选择对话框 =====
    Dialog {
        id: deviceDialog
        property string mode: "add"
        property string errorText: ""
        property var deviceModel: []

        width: 420
        height: 196
        modal: true
        padding: 0
        title: ""
        parent: Overlay.overlay

        property real centerX: parent ? (parent.width - width) / 2 : 0
        property real centerY: parent ? (parent.height - height) / 2 : 0
        x: centerX
        y: centerY
        transformOrigin: Item.Center

        // 入场 / 出场：原地缩放
        enter: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "scale"
                    from: 0.9
                    to: 1.0
                    duration: 180
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "opacity"
                    from: 0.0
                    to: 1.0
                    duration: 180
                    easing.type: Easing.OutCubic
                }
            }
        }
        exit: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "scale"
                    to: 0.9
                    duration: 150
                    easing.type: Easing.InCubic
                }
                NumberAnimation {
                    property: "opacity"
                    to: 0.0
                    duration: 150
                    easing.type: Easing.InCubic
                }
            }
        }

        onAboutToShow: {
            errorText = ""
            var rawNames = AudioHelper.deviceNames()
            var names = []
            for (var i = 0; i < rawNames.length; ++i)
                names.push(rawNames[i])
            deviceModel = names

            if (names.length === 0) {
                deviceCombo.currentIndex = -1
                return
            }

            var target = 0
            if (mode === "change" && root.selectedIndex >= 0) {
                var currentName = AudioHelper.relatedDeviceName(root.selectedIndex)
                var found = names.indexOf(currentName)
                if (found >= 0)
                    target = found
            }
            deviceCombo.currentIndex = target
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        Overlay.modal: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"
        }

        header: Item {
            implicitHeight: 44

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                height: 32
                spacing: 4

                // 返回按钮
                C.IconButton {
                    iconSource: "qrc:/ico/back.svg"
                    iconSize: 16
                    hoverScale: 1.1
                    pressScale: 0.96
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 32
                    onClicked: deviceDialog.reject()
                }

                Text {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    text: deviceDialog.mode === "add" ? "选择音频设备" : "修改关联设备"
                    color: T.Theme.textPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightSemibold
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }

                // 确认按钮（右上角）
                C.AppButton {
                    Layout.alignment: Qt.AlignVCenter
                    primary: true
                    text: "确定"
                    enabled: deviceCombo.count > 0 && deviceCombo.currentText !== ""
                    onClicked: {
                        var name = deviceCombo.currentText
                        if (name === "") return
                        var id = AudioHelper.deviceIdByName(name)
                        var isAdd = deviceDialog.mode === "add"
                        var err = ""
                        if (isAdd)
                            err = AudioHelper.addRelated(root.pendingTaskName, root.pendingTaskPath,
                                                         root.pendingType, name, id)
                        else
                            err = AudioHelper.changeRelatedDevice(root.selectedIndex, name, id)
                        if (err !== "") {
                            deviceDialog.errorText = err
                            return
                        }
                        deviceDialog.accept()
                        if (isAdd) {
                            root.resetPendingTask()
                            addDialog.accept()
                        }
                    }
                }
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 4
                anchors.bottomMargin: 16
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: deviceDialog.mode === "add"
                          ? "请选择需要关联的音频设备："
                          : "请选择新的音频设备："
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    font.pixelSize: T.Theme.fontSizeMedium
                    wrapMode: Text.Wrap
                }

                C.AppComboBox {
                    id: deviceCombo
                    Layout.fillWidth: true
                    model: deviceDialog.deviceModel
                }

                Text {
                    Layout.fillWidth: true
                    visible: deviceDialog.errorText !== "" || deviceDialog.deviceModel.length === 0
                    text: deviceDialog.errorText !== ""
                          ? deviceDialog.errorText
                          : "未检测到可用的音频输出设备"
                    color: deviceDialog.errorText !== ""
                           ? T.Theme.danger : T.Theme.textTertiary
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    font.pixelSize: T.Theme.fontSizeSmall
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    // ===== 场景标记对话框 =====
    Dialog {
        id: tagDialog
        width: 420
        height: 204
        modal: true
        padding: 0
        title: ""
        parent: Overlay.overlay

        property int currentTag: 0   // 0: 游戏, 1: 影音
        property real centerX: parent ? (parent.width - width) / 2 : 0
        property real centerY: parent ? (parent.height - height) / 2 : 0
        x: centerX
        y: centerY
        transformOrigin: Item.Center

        onAboutToShow: {
            var tag = root.selectedIndex >= 0 ? AudioHelper.relatedTag(root.selectedIndex) : ""
            currentTag = tag === "影音" ? 1 : 0
        }

        enter: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "scale"
                    from: 0.9
                    to: 1.0
                    duration: 180
                    easing.type: Easing.OutCubic
                }
                NumberAnimation {
                    property: "opacity"
                    from: 0.0
                    to: 1.0
                    duration: 180
                    easing.type: Easing.OutCubic
                }
            }
        }
        exit: Transition {
            ParallelAnimation {
                NumberAnimation {
                    property: "scale"
                    to: 0.9
                    duration: 150
                    easing.type: Easing.InCubic
                }
                NumberAnimation {
                    property: "opacity"
                    to: 0.0
                    duration: 150
                    easing.type: Easing.InCubic
                }
            }
        }

        background: Rectangle {
            radius: T.Theme.radiusXLarge
            color: T.Theme.bgCard
            border.width: 1
            border.color: T.Theme.separator
        }

        Overlay.modal: Rectangle {
            color: T.Theme.isDark ? "#80000000" : "#33000000"
        }

        header: Item {
            implicitHeight: 44

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                height: 32
                spacing: 4

                // 返回按钮
                C.IconButton {
                    iconSource: "qrc:/ico/back.svg"
                    iconSize: 16
                    hoverScale: 1.1
                    pressScale: 0.96
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 32
                    onClicked: tagDialog.reject()
                }

                Text {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    text: "标记应用场景"
                    color: T.Theme.textPrimary
                    font.pixelSize: T.Theme.fontSizeLarge
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightSemibold
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }

                // 确认按钮（右上角）
                C.AppButton {
                    Layout.alignment: Qt.AlignVCenter
                    primary: true
                    text: "确定"
                    onClicked: {
                        AudioHelper.setRelatedTag(root.selectedIndex,
                                                  tagDialog.currentTag === 0 ? "游戏" : "影音")
                        tagDialog.accept()
                    }
                }
            }
        }

        contentItem: Item {
            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                anchors.topMargin: 2
                anchors.bottomMargin: 16
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: "请选择该任务的应用场景："
                    color: T.Theme.textSecondary
                    font.family: T.Theme.fontPrimary
                    font.weight: T.Theme.fontWeightRegular
                    font.pixelSize: T.Theme.fontSizeMedium
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Repeater {
                        model: [
                            { label: "游戏", icon: "qrc:/ico/gamepad.svg" },
                            { label: "影音", icon: "qrc:/ico/headphone.svg" }
                        ]

                        delegate: Rectangle {
                            id: tagOption
                            property bool selected: tagDialog.currentTag === index

                            Layout.fillWidth: true
                            Layout.preferredHeight: 90
                            radius: T.Theme.radiusMedium
                            color: selected
                                   ? Qt.rgba(T.Theme.accent.r, T.Theme.accent.g,
                                             T.Theme.accent.b, T.Theme.isDark ? 0.22 : 0.12)
                                   : mouseArea.containsMouse ? T.Theme.fillSecondary
                                                             : T.Theme.fillTertiary

                            // 选中内边框
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 1
                                radius: T.Theme.radiusMedium - 1
                                color: "transparent"
                                border.width: tagOption.selected ? 2 : 0
                                border.color: T.Theme.accent
                            }

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 8

                                Rectangle {
                                    Layout.alignment: Qt.AlignHCenter
                                    width: 34
                                    height: 34
                                    radius: T.Theme.radiusSmall
                                    color: T.Theme.bgCard

                                    Item {
                                        anchors.centerIn: parent
                                        width: 20
                                        height: 20

                                        Image {
                                            id: optionIcon
                                            anchors.fill: parent
                                            source: modelData.icon
                                            sourceSize: Qt.size(20, 20)
                                            fillMode: Image.PreserveAspectFit
                                            visible: false
                                        }

                                        ColorOverlay {
                                            anchors.fill: parent
                                            source: optionIcon
                                            color: tagOption.selected
                                                   ? T.Theme.accent : T.Theme.textSecondary
                                        }
                                    }
                                }

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: modelData.label
                                    color: tagOption.selected ? T.Theme.accent : T.Theme.textPrimary
                                    font.family: T.Theme.fontPrimary
                                    font.weight: tagOption.selected
                                                 ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                                    font.pixelSize: T.Theme.fontSizeMedium
                                }
                            }

                            MouseArea {
                                id: mouseArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: tagDialog.currentTag = index
                            }
                        }
                    }
                }
            }
        }
    }

    // ===== 提示（顶部 Toast，支持多条列表、点击关闭、3 秒自动消失） =====
    C.AppToast {
        id: duplicateToast
    }
}

