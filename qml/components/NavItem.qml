import QtQuick
import QtQuick.Controls
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 侧边栏导航项：icon 与文字颜色一致，hover 突出，进入时 icon 晃动微交互
Button {
    id: control

    property string iconSource: ""
    property string label: ""

    implicitHeight: T.Theme.navItemHeight
    // 选中状态由外部 checked 绑定控制，禁止按钮点击时自行切换（否则点击当前项会取消选中）
    checkable: false

    // 当前文字/图标颜色（选中时白色，否则主文字色）
    property color contentColor: control.checked ? T.Theme.textOnAccent : T.Theme.textPrimary

    // hover 突出背景（强调色淡色）
    property color hoverColor: Qt.rgba(T.Theme.accent.r, T.Theme.accent.g, T.Theme.accent.b, 0.12)

    background: Rectangle {
        radius: T.Theme.radiusMedium
        // 选中背景由 Sidebar 的滑动指示器提供，这里仅处理 hover
        color: control.hovered && !control.checked ? control.hoverColor : "transparent"
        Behavior on color { ColorAnimation { duration: 150 } }
    }

    contentItem: Row {
        spacing: 8
        leftPadding: 10
        anchors.verticalCenter: parent.verticalCenter

        // 原图（隐藏，作为 ColorOverlay 源）
        Image {
            id: iconImage
            source: control.iconSource
            width: 18
            height: 18
            sourceSize.width: 18
            sourceSize.height: 18
            visible: false
        }

        // 着色后的图标（与文字颜色一致），带缩放微交互
        Item {
            id: iconWrapper
            width: 18
            height: 18
            anchors.verticalCenter: parent.verticalCenter

            ColorOverlay {
                anchors.fill: parent
                source: iconImage
                color: control.contentColor
                // 颜色渐变过渡，与选择框滑动同步
                Behavior on color { ColorAnimation { duration: 250 } }
            }

            scale: iconWrapper.iconScale
            transformOrigin: Item.Center

            property real iconScale: 1.0
        }

        Text {
            text: control.label
            font.pixelSize: T.Theme.fontSizeMedium
            font.family: T.Theme.fontPrimary
            font.weight: control.checked ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
            color: control.contentColor
            anchors.verticalCenter: parent.verticalCenter
            // 颜色渐变过渡，与选择框滑动同步
            Behavior on color { ColorAnimation { duration: 250 } }
        }
    }

    // 光标进入时触发缩放微交互（先放大再还原）
    onHoveredChanged: {
        if (hovered && !checked)
            scaleAnim.restart()
    }

    SequentialAnimation {
        id: scaleAnim
        NumberAnimation { target: iconWrapper; property: "iconScale"; to: 1.15; duration: 90; easing.type: Easing.OutQuad }
        NumberAnimation { target: iconWrapper; property: "iconScale"; to: 1.0; duration: 120; easing.type: Easing.OutQuad }
    }
}
