import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 通用图标按钮：支持 hover 缩放/旋转、点击旋转等微交互
Button {
    id: control

    property string iconSource: ""
    property int iconSize: 16
    property color iconColor: T.Theme.textPrimary
    // hover 时放大到的倍数（1.0 表示不缩放）
    property real hoverScale: 1.0
    // 按下时缩小到的倍数（1.0 表示不缩放）
    property real pressScale: 1.0
    // hover 时旋转到的角度（负值为逆时针）
    property real hoverRotation: 0
    // 点击时追加旋转角度（负值为逆时针）
    property real clickRotation: 0
    // hover/down 是否显示背景块
    property bool washBackground: true
    property int cornerRadius: 6
    property int backgroundInset: 3
    // 悬浮提示文本（可选）
    property string tooltipText: ""
    // hover 时图标/背景色（默认保持不变）
    property color hoverIconColor: iconColor
    property color hoverWashColor: T.Theme.titlebarWash

    implicitWidth: 32
    implicitHeight: 32
    padding: 0
    opacity: enabled ? 1.0 : 0.4

    background: Rectangle {
        anchors.fill: parent
        anchors.margins: control.backgroundInset
        radius: control.cornerRadius
        visible: control.washBackground
        color: control.down
               ? T.Theme.titlebarWashStrong
               : control.hovered ? control.hoverWashColor : "transparent"
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    contentItem: Item {
        // 只旋转图标本身，不旋转 hover 背景
        Item {
            id: iconWrapper
            anchors.centerIn: parent
            width: control.iconSize
            height: control.iconSize

            // 原图（隐藏，作为 ColorOverlay 源）
            Image {
                id: iconImage
                anchors.fill: parent
                source: control.iconSource
                sourceSize.width: control.iconSize
                sourceSize.height: control.iconSize
                fillMode: Image.PreserveAspectFit
                visible: false
            }

            ColorOverlay {
                anchors.fill: parent
                source: iconImage
                color: control.hovered ? control.hoverIconColor : control.iconColor
            }
        }
    }

    scale: 1.0
    transformOrigin: Item.Center

    onHoveredChanged: {
        if (hovered) {
            if (hoverScale !== 1.0) {
                hoverScaleOut.stop()
                hoverScaleIn.restart()
            }
            if (hoverRotation !== 0 && !clickSpinAnim.running) {
                hoverRotateOut.stop()
                hoverRotateIn.restart()
            }
        } else {
            if (hoverScale !== 1.0) {
                hoverScaleIn.stop()
                hoverScaleOut.restart()
            }
            // 点击旋转动画进行中：不因鼠标移出而中断，待其完成后再回到目标角度
            if (hoverRotation !== 0 && !clickSpinAnim.running) {
                hoverRotateIn.stop()
                hoverRotateOut.restart()
            }
        }
    }

    onClicked: {
        if (clickRotation !== 0) {
            hoverRotateIn.stop()
            hoverRotateOut.stop()
            clickSpinAnim.from = iconWrapper.rotation
            clickSpinAnim.to = iconWrapper.rotation + control.clickRotation
            clickSpinAnim.restart()
        }
    }

    onPressedChanged: {
        if (pressScale === 1.0)
            return
        hoverScaleIn.stop()
        hoverScaleOut.stop()
        if (pressed) {
            pressScaleDown.restart()
        } else {
            pressScaleUp.to = hovered ? hoverScale : 1.0
            pressScaleUp.restart()
        }
    }

    NumberAnimation {
        id: pressScaleDown
        target: control
        property: "scale"
        to: control.pressScale
        duration: 90
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: pressScaleUp
        target: control
        property: "scale"
        duration: 110
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: hoverScaleIn
        target: control
        property: "scale"
        to: control.hoverScale
        duration: 110
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: hoverScaleOut
        target: control
        property: "scale"
        to: 1.0
        duration: 110
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: hoverRotateIn
        target: iconWrapper
        property: "rotation"
        to: control.hoverRotation
        duration: 140
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: hoverRotateOut
        target: iconWrapper
        property: "rotation"
        to: 0
        duration: 140
        easing.type: Easing.OutQuad
    }

    NumberAnimation {
        id: clickSpinAnim
        target: iconWrapper
        property: "rotation"
        duration: 450
        easing.type: Easing.OutCubic
        onFinished: {
            // 先归一化到等效角度（避免重置时视觉跳变），再平滑归位到当前 hover 目标
            var normalized = iconWrapper.rotation % 360
            if (normalized > 180)
                normalized -= 360
            if (normalized <= -180)
                normalized += 360
            iconWrapper.rotation = normalized

            var target = (control.hovered && control.hoverRotation !== 0)
                         ? control.hoverRotation : 0
            if (Math.abs(normalized - target) > 0.5) {
                if (target !== 0)
                    hoverRotateIn.restart()
                else
                    hoverRotateOut.restart()
            }
        }
    }

    // 统一风格的悬浮提示窗
    ToolTip {
        id: controlTooltip
        visible: control.hovered && control.tooltipText !== ""
        delay: 450
        padding: 0
        text: control.tooltipText

        background: Rectangle {
            radius: T.Theme.radiusMedium
            color: T.Theme.bgOverlay
            border.width: 1
            border.color: T.Theme.separator
        }

        contentItem: Item {
            implicitWidth: tipText.implicitWidth + 20
            implicitHeight: tipText.implicitHeight + 12

            Text {
                id: tipText
                anchors.centerIn: parent
                text: control.tooltipText
                color: T.Theme.textPrimary
                font.family: T.Theme.fontPrimary
                font.pixelSize: T.Theme.fontSizeSmall
                font.weight: T.Theme.fontWeightMedium
                renderType: Text.QtRendering
            }
        }
    }
}
