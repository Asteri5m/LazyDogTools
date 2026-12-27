import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import Qt5Compat.GraphicalEffects
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T

// 磁盘/文件夹浏览：替代原 DiskWidget
// 单击选中（文件/文件夹均可），双击文件夹进入；支持面包屑跳转与双击路径栏编辑路径
Item {
    id: root

    property string currentPath: ""
    property string selectedPath: ""
    property var pathSegments: []
    property bool editingPath: false
    property string editPathText: ""
    property double lastCrumbClickTime: 0
    property string lastCrumbClickPath: ""
    readonly property real pixelSnapDpr: Screen.devicePixelRatio

    signal itemSelected(string name, string path, string type)
    signal toastRequested(string message)

    // 把滚动列表内容的顶边对齐到物理像素网格，避免高 DPI 滚动时
    // 图标纹理在亚像素位置上逐帧重采样导致边缘闪烁
    function pixelSnapOffset(flickable) {
        if (!flickable)
            return 0
        var dpr = root.pixelSnapDpr > 0 ? root.pixelSnapDpr : 1
        var p = flickable.parent
        var baseY = p ? p.mapToItem(null, flickable.x, flickable.y).y : flickable.y
        var top = (baseY - flickable.contentY) * dpr
        return (Math.round(top) - top) / dpr
    }

    function reset() {
        currentPath = ""
        selectedPath = ""
        editingPath = false
        editPathText = ""
        lastCrumbClickTime = 0
        lastCrumbClickPath = ""
    }

    function clearSelection() {
        selectedPath = ""
    }

    function cancelEditPath() {
        if (!editingPath) return
        editingPath = false
        editPathText = ""
        pathInput.focus = false
    }

    onCurrentPathChanged: {
        root.updatePathSegments()
    }

    Component.onCompleted: {
        root.updatePathSegments()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 4

        // 路径导航：上级按钮 + 目录行
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            spacing: 4

            IconButton {
                Layout.preferredWidth: 32
                Layout.preferredHeight: 32
                iconSource: "qrc:/ico/up.svg"
                iconSize: 16
                hoverScale: 1.1
                backgroundInset: 0
                cornerRadius: T.Theme.radiusSmall
                enabled: root.currentPath !== ""
                onClicked: {
                    root.cancelEditPath()
                    root.goUp()
                }
            }

            // 目录行容器
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 32

                // 普通态：可点击的面包屑目录
                Rectangle {
                    id: pathBar
                    anchors.fill: parent
                    visible: !root.editingPath
                    radius: T.Theme.radiusSmall
                    color: T.Theme.bgCard
                    clip: true

                    // 点击空白处：双击进入路径编辑
                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.handlePathBarClick()
                    }

                    Flickable {
                        id: crumbFlick
                        anchors.left: parent.left
                        anchors.leftMargin: 4
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(0, Math.min(crumbRow.width, pathBar.width - 8))
                        contentWidth: crumbRow.width
                        contentHeight: height
                        clip: true
                        interactive: contentWidth > width
                        boundsBehavior: Flickable.StopAtBounds

                        onContentWidthChanged: {
                            contentX = Math.max(0, contentWidth - width)
                        }
                        onWidthChanged: {
                            contentX = Math.max(0, contentWidth - width)
                        }

                        Row {
                            id: crumbRow
                            height: crumbFlick.height
                            spacing: 0

                            Repeater {
                                model: root.pathSegments

                                delegate: Row {
                                    height: crumbRow.height

                                    Rectangle {
                                        id: segmentButton
                                        width: segmentText.implicitWidth + 16
                                        height: 24
                                        anchors.verticalCenter: parent.verticalCenter
                                        radius: T.Theme.radiusSmall
                                        color: segmentMouse.containsMouse
                                               ? T.Theme.fillTertiary : "transparent"

                                        Text {
                                            id: segmentText
                                            anchors.centerIn: parent
                                            text: modelData.name
                                            color: segmentMouse.containsMouse
                                                   || index === root.pathSegments.length - 1
                                                   ? T.Theme.textPrimary : T.Theme.textSecondary
                                            font.family: T.Theme.fontPrimary
                                            font.weight: index === root.pathSegments.length - 1
                                                         ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                                            font.pixelSize: T.Theme.fontSizeMedium
                                        }

                                        MouseArea {
                                            id: segmentMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: root.handleCrumbClick(modelData.path)
                                        }
                                    }

                                    Text {
                                        visible: index < root.pathSegments.length - 1
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "›"
                                        color: T.Theme.textTertiary
                                        font.family: T.Theme.fontPrimary
                                        font.pixelSize: T.Theme.fontSizeMedium
                                    }
                                }
                            }
                        }
                    }
                }

                // 编辑态：路径输入框
                Rectangle {
                    id: editBar
                    anchors.fill: parent
                    visible: root.editingPath
                    radius: T.Theme.radiusSmall
                    color: T.Theme.bgCard

                    // 聚焦高亮内边框
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 1
                        radius: T.Theme.radiusSmall - 1
                        color: "transparent"
                        border.width: pathInput.activeFocus ? 2 : 0
                        border.color: T.Theme.accent
                        z: 1
                    }

                    // 右侧回车按钮（微交互同搜索框关闭按钮）
                    IconButton {
                        id: submitPathButton
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        width: 22
                        height: 22
                        iconSource: "qrc:/ico/enter.svg"
                        iconSize: 14
                        washBackground: true
                        backgroundInset: 0
                        cornerRadius: 11
                        onClicked: root.submitEditPath()
                    }

                    TextField {
                        id: pathInput
                        ContextMenu.menu: TextContextMenu { editor: pathInput }
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: submitPathButton.left
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        height: 28
                        leftPadding: 2
                        rightPadding: 2
                        topPadding: 0
                        bottomPadding: 0
                        placeholderText: "输入路径后回车跳转"
                        placeholderTextColor: T.Theme.textTertiary
                        color: T.Theme.textPrimary
                        selectionColor: T.Theme.accent
                        selectedTextColor: T.Theme.textOnAccent
                        font.family: T.Theme.fontPrimary
                        font.pixelSize: T.Theme.fontSizeMedium
                        verticalAlignment: TextInput.AlignVCenter
                        text: root.editPathText
                        onTextEdited: root.editPathText = text
                        onAccepted: root.submitEditPath()
                        Keys.onEscapePressed: root.cancelEditPath()
                        background: Item {}
                    }
                }
            }
        }

        // 文件列表
        ListView {
            id: fileList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            transform: Translate { y: root.pixelSnapOffset(fileList) }
            model: root.currentPath === "" ? AudioHelper.listDrives()
                                           : AudioHelper.listDirectory(root.currentPath)
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: Rectangle {
                id: row

                width: fileList.width
                height: 44
                radius: T.Theme.radiusSmall
                color: root.selectedPath === modelData
                       ? Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b,
                                 T.Theme.isDark ? 0.22 : 0.12)
                       : mouseArea.containsMouse ? T.Theme.fillSecondary : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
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
                            source: "image://icon/" + modelData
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
                            text: root.displayName(modelData)
                            color: root.selectedPath === modelData
                                   ? T.Theme.accent : T.Theme.textPrimary
                            font.family: T.Theme.fontPrimary
                            font.weight: root.selectedPath === modelData
                                         ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                            font.pixelSize: T.Theme.fontSizeMedium
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: root.itemTypeLabel(modelData)
                            color: T.Theme.textTertiary
                            font.family: T.Theme.fontPrimary
                            font.weight: T.Theme.fontWeightRegular
                            font.pixelSize: T.Theme.fontSizeSmall
                            elide: Text.ElideRight
                        }
                    }

                    // 选中对勾
                    Item {
                        width: 14
                        height: 14
                        visible: root.selectedPath === modelData
                        Layout.alignment: Qt.AlignVCenter

                        Image {
                            id: checkImage
                            anchors.fill: parent
                            source: "qrc:/ico/check.svg"
                            sourceSize.width: 14
                            sourceSize.height: 14
                            fillMode: Image.PreserveAspectFit
                            visible: false
                        }
                        ColorOverlay {
                            anchors.fill: parent
                            source: checkImage
                            color: T.Theme.accent
                        }
                    }
                }

                MouseArea {
                    id: mouseArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onPressed: root.cancelEditPath()
                    onClicked: root.handleClick(modelData)
                    onDoubleClicked: root.handleDoubleClick(modelData)
                }
            }
        }
    }

    // ===== 路径处理 =====
    function updatePathSegments() {
        var segs = [{ name: "此设备", path: "" }]
        var path = root.currentPath
        if (path !== "") {
            var normalized = path.replace(/\\/g, "/")
            if (/^[A-Za-z]:$/.test(normalized))
                normalized += "/"

            var parts = normalized.split("/")
            var acc = ""
            for (var i = 0; i < parts.length; ++i) {
                var token = parts[i]
                if (token === "") continue

                if (acc === "") {
                    if (/^[A-Za-z]:$/.test(token)) {
                        acc = token + "/"
                        segs.push({ name: token, path: acc })
                    } else {
                        acc = "/" + token
                        segs.push({ name: token, path: acc })
                    }
                } else {
                    if (!acc.endsWith("/"))
                        acc += "/"
                    acc += token
                    segs.push({ name: token, path: acc })
                }
            }
        }
        root.pathSegments = segs
    }

    function jumpToSegment(path) {
        root.cancelEditPath()
        root.setDirectory(path)
    }

    // 目录段点击：单击跳转，短时间内再次点击同一目录段则进入路径编辑
    function handleCrumbClick(path) {
        var now = Date.now()
        if (now - root.lastCrumbClickTime <= 400 && root.lastCrumbClickPath === path) {
            root.lastCrumbClickTime = 0
            root.lastCrumbClickPath = ""
            root.beginEditPath()
            return
        }
        root.lastCrumbClickTime = now
        root.lastCrumbClickPath = path
        root.jumpToSegment(path)
    }

    // 目录行空白区域点击：双击进入路径编辑
    function handlePathBarClick() {
        var now = Date.now()
        if (now - root.lastCrumbClickTime <= 400) {
            root.lastCrumbClickTime = 0
            root.lastCrumbClickPath = ""
            root.beginEditPath()
            return
        }
        root.lastCrumbClickTime = now
        root.lastCrumbClickPath = ""
    }

    function beginEditPath() {
        if (root.editingPath) return
        root.editPathText = root.currentPath
        root.editingPath = true
        Qt.callLater(function() {
            if (root.editingPath) {
                pathInput.forceActiveFocus()
                pathInput.cursorPosition = pathInput.text.length
            }
        })
    }

    function finishEditPath() {
        root.editingPath = false
        root.editPathText = ""
        pathInput.focus = false
    }

    function submitEditPath() {
        var input = root.editPathText.trim()
        if (input === "" || input === "此设备") {
            root.finishEditPath()
            root.setDirectory("")
            return
        }

        var path = input.replace(/\\/g, "/")
        if (/^[A-Za-z]:$/.test(path))
            path += "/"
        while (path.length > 3 && path.endsWith("/"))
            path = path.substring(0, path.length - 1)

        var hasValidPrefix = /^[A-Za-z]:\//.test(path) || path.startsWith("//")
        if (!hasValidPrefix || !AudioHelper.isDirectory(path)) {
            root.toastRequested("路径不存在，请检查后重试")
            Qt.callLater(function() {
                if (root.editingPath)
                    pathInput.forceActiveFocus()
            })
            return
        }

        root.finishEditPath()
        root.setDirectory(path)
    }

    function displayName(path) {
        if (root.currentPath === "") return path  // 盘符
        return fileName(path)
    }

    function fileName(path) {
        var idx = path.lastIndexOf("/")
        return idx >= 0 ? path.substring(idx + 1) : path
    }

    function itemTypeLabel(path) {
        if (root.currentPath === "") return "磁盘"
        return AudioHelper.isDirectory(path) ? "文件夹" : "文件"
    }

    function handleClick(path) {
        var isDir = AudioHelper.isDirectory(path)
        var name = isDir ? root.displayName(path) : root.fileName(path)
        root.selectedPath = path
        root.itemSelected(name, path, isDir ? "文件夹" : "文件")
    }

    function handleDoubleClick(path) {
        if (!AudioHelper.isDirectory(path)) return
        root.setDirectory(path)
    }

    function setDirectory(path) {
        if (root.currentPath === path) return
        root.currentPath = path
        root.selectedPath = ""
        root.itemSelected("", "", "")
    }

    function goUp() {
        if (root.currentPath === "") return
        var trimmed = root.currentPath
        if (trimmed.endsWith("/") && trimmed.length > 1)
            trimmed = trimmed.substring(0, trimmed.length - 1)

        var idx = trimmed.lastIndexOf("/")
        var parentPath = ""
        if (idx > 0) {
            parentPath = trimmed.substring(0, idx)
            // 回到盘符根时保留 "/"，如 "C:" -> "C:/"
            if (parentPath.endsWith(":"))
                parentPath += "/"
        }
        root.setDirectory(parentPath)
    }
}
