import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 自绘标题栏（参考 Arke 设计）：icon + 标题 + 最小化/最大化/关闭按钮
Rectangle {
    id: root

    property string windowTitle: ""
    property string windowIcon: "qrc:/ico/favicon_64.ico"
    property bool resizable: true          // 是否可调节大小（false 时隐藏最大化按钮）
    property bool maximized: false         // 当前是否最大化（决定按钮显示"还原"图标）
    property bool restoreOnDrag: false     // 自定义最大化时，拖动标题栏先触发还原

    property color titleColor: T.Theme.textPrimary

    height: T.Theme.titlebarHeight
    color: T.Theme.bgSurface

    signal minimizeRequested()
    signal maximizeRequested()
    signal closeRequested()
    // 自定义最大化拖动还原请求（携带标题栏内光标位置）
    signal dragRestoreRequested(real localX, real localY)

    // 拖动窗口（底层，按钮在上层可正常点击）
    MouseArea {
        id: moveArea
        anchors.fill: parent
        property real pressX: 0
        property real pressY: 0
        property bool moveStarted: false

        onPressed: (mouse) => {
            pressX = mouse.x
            pressY = mouse.y
            moveStarted = false
        }
        onPositionChanged: (mouse) => {
            if (!pressed || moveStarted)
                return
            if (Math.abs(mouse.x - pressX) < 5 && Math.abs(mouse.y - pressY) < 5)
                return
            moveStarted = true
            if (root.restoreOnDrag && root.maximized)
                root.dragRestoreRequested(mouse.x, mouse.y)
            root.Window.window.startSystemMove()
        }
        onReleased: moveStarted = false
        onCanceled: moveStarted = false
        onDoubleClicked: {
            // 双击标题栏切换最大化
            if (root.resizable)
                root.maximizeRequested()
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // icon
        Image {
            source: root.windowIcon
            width: 18
            height: 18
            sourceSize.width: 18
            sourceSize.height: 18
            Layout.leftMargin: 12
            Layout.alignment: Qt.AlignVCenter
        }

        // 标题
        Text {
            text: root.windowTitle
            color: root.titleColor
            font.pixelSize: T.Theme.fontSizeMedium
            font.family: T.Theme.fontPrimary
            font.weight: T.Theme.fontWeightRegular
            Layout.leftMargin: 8
            Layout.alignment: Qt.AlignVCenter
            elide: Text.ElideRight
        }

        Item { Layout.fillWidth: true }

        // 最小化
        TitleBarButton {
            type: "minimize"
            onClicked: root.minimizeRequested()
        }

        // 最大化 / 还原（不可调节大小的窗口隐藏）
        TitleBarButton {
            visible: root.resizable
            type: root.maximized ? "restore" : "maximize"
            onClicked: root.maximizeRequested()
        }

        // 关闭
        TitleBarButton {
            type: "close"
            danger: true
            onClicked: root.closeRequested()
        }
    }
}
