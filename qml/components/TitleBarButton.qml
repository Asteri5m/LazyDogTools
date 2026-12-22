import QtQuick
import QtQuick.Controls
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 标题栏按钮（参考 Arke 设计）：透明背景，hover 中性叠色，关闭按钮 hover 红色
Button {
    id: control

    // 按钮类型：minimize / maximize / restore / close
    property string type: "minimize"
    // 是否使用危险色（关闭按钮）
    property bool danger: false

    implicitWidth: 40
    implicitHeight: 32

    // 图标颜色
    property color iconColor: T.Theme.textPrimary

    // 根据类型映射图标资源（Arke 原始 SVG）
    property string iconSource: {
        switch (control.type) {
        case "minimize": return "qrc:/ico/win-min.svg"
        case "maximize": return "qrc:/ico/win-max.svg"
        case "restore":  return "qrc:/ico/win-restore.svg"
        case "close":    return "qrc:/ico/win-close.svg"
        default:         return ""
        }
    }

    background: Rectangle {
        // 圆角背景，比按钮略小，形成紧凑圆角效果
        anchors.fill: parent
        anchors.margins: 3
        radius: 6
        color: control.down
               ? (control.danger ? T.Theme.titlebarClosePressed : T.Theme.titlebarWashStrong)
               : control.hovered
                 ? (control.danger ? T.Theme.titlebarClose : T.Theme.titlebarWash)
                 : "transparent"
        Behavior on color { ColorAnimation { duration: 100 } }
    }

    contentItem: Item {
        // 原图（隐藏，仅作为 ColorOverlay 的源）
        Image {
            id: iconImage
            source: control.iconSource
            width: 16
            height: 16
            anchors.centerIn: parent
            sourceSize.width: 16
            sourceSize.height: 16
            fillMode: Image.PreserveAspectFit
            visible: false
        }

        // 着色后的图标
        ColorOverlay {
            anchors.fill: iconImage
            source: iconImage
            color: (control.danger && control.hovered)
                   ? "#FFFFFF" : control.iconColor
        }
    }
}
