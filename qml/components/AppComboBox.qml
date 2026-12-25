import QtQuick
import QtQuick.Controls
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 现代化下拉框：浅灰填充按钮 + 圆角卡片弹出菜单 + 选中项强调色
ComboBox {
    id: control

    property string configKey: ""   // 关联的配置 key（可选）
    property bool outlined: false   // 描边卡片样式（在页面背景上更清晰）
    // 弹出菜单宽度（0 表示自适应内容；默认自适应）
    property int popupWidth: 0

    implicitHeight: 28
    implicitWidth: 130

    font.pixelSize: T.Theme.fontSizeMedium
    font.family: T.Theme.fontPrimary
    font.weight: T.Theme.fontWeightRegular

    // 文本测量
    FontMetrics {
        id: fontMetrics
        font: control.font
    }

    // 计算弹出菜单宽度：取最长选项文本宽度，至少不小于控件宽度
    function contentWidth() {
        var maxW = 0
        var m = control.model
        var count = m ? m.length : 0
        for (var i = 0; i < count; i++) {
            var w = fontMetrics.advanceWidth(m[i])
            if (w > maxW) maxW = w
        }
        // 文字左边距 12 + 右边距 4 + popup padding 8，至少等于控件宽度
        return Math.max(control.width, maxW + 24)
    }

    // 按钮背景：浅灰填充，hover/down 加深，禁用时更浅
    background: Rectangle {
        radius: T.Theme.radiusMedium
        color: !control.enabled ? T.Theme.controlDisabled
             : control.outlined
               ? (control.down ? T.Theme.fillSecondary
                  : control.hovered ? T.Theme.fillTertiary : T.Theme.bgCard)
               : (control.down ? T.Theme.fillSecondary
                  : control.hovered ? T.Theme.controlHover
                  : T.Theme.fillTertiary)
        border.width: control.outlined ? 1 : 0
        border.color: control.outlined
                      ? (control.popup.visible ? T.Theme.accent : T.Theme.separator)
                      : "transparent"
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    contentItem: Text {
        leftPadding: 10
        rightPadding: control.indicator.width + 6
        text: control.displayText
        font: control.font
        color: control.enabled ? T.Theme.textPrimary : T.Theme.textTertiary
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }

    // 下拉箭头（SVG chevron-down，展开时旋转 180°）
    indicator: Item {
        x: control.width - width - 10
        y: (control.availableHeight - height) / 2
        width: 16
        height: 16

        rotation: control.popup.visible ? 180 : 0
        Behavior on rotation { NumberAnimation { duration: 150 } }

        // 原图（隐藏，作为 ColorOverlay 源）
        Image {
            id: chevronImage
            anchors.fill: parent
            source: "qrc:/ico/chevron-down.svg"
            sourceSize.width: 16
            sourceSize.height: 16
            fillMode: Image.PreserveAspectFit
            visible: false
        }

        // 着色后的箭头（禁用时更浅）
        ColorOverlay {
            anchors.fill: parent
            source: chevronImage
            color: control.enabled ? T.Theme.textSecondary : T.Theme.textTertiary
        }
    }

    // 弹出菜单项
    delegate: ItemDelegate {
        id: itemDelegate
        width: ListView.view.width
        height: 34

        contentItem: Item {
            // 文字：保持原本左侧位置（leftPadding 12）
            Text {
                id: textItem
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: 4

                text: modelData
                font: control.font
                color: itemDelegate.highlighted ? T.Theme.accent : T.Theme.textPrimary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight

                // 长内容 hover 显示完整文本
                ToolTip.visible: hovered && truncated
                ToolTip.text: modelData
            }

            // 对勾：紧贴文字左侧，仅选中项显示，颜色与选中文字一致
            Item {
                id: checkIcon
                width: 14
                height: 14
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: textItem.left
                anchors.rightMargin: 4
                visible: control.currentIndex === index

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
                    color: itemDelegate.highlighted ? T.Theme.accent : T.Theme.textPrimary
                }
            }
        }
        highlighted: control.highlightedIndex === index
        background: Rectangle {
            // 内圆角 + 弹出层内边距 = 外圆角，保证同心圆角间距一致
            radius: T.Theme.radiusLarge - T.Theme.paddingSmall
            color: itemDelegate.highlighted ? T.Theme.fillTertiary : "transparent"
        }
    }

    // 弹出菜单：宽度自适应内容（或手动指定），右对齐控件避免超出窗口
    popup: Popup {
        y: control.height + 6
        width: control.popupWidth > 0 ? control.popupWidth : control.contentWidth()
        // 右边缘对齐控件右边缘，向左展开，避免超出父窗口右边界
        x: control.width - width
        implicitHeight: Math.min(contentItem.implicitHeight + 8, 280)
        padding: 4

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}

            // 弹簧滚动：边界回弹 + 带松手速度的惯性滚动（低阻尼）
            boundsBehavior: Flickable.OvershootBounds
            flickDeceleration: 1500
            maximumFlickVelocity: 4000
        }

        background: Rectangle {
            radius: T.Theme.radiusLarge
            color: T.Theme.bgOverlay
            border.width: 1
            border.color: T.Theme.separator
        }
    }
}
