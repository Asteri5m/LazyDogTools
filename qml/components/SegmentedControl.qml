import QtQuick
import QtQuick.Controls
import LazyDogTools.Theme 1.0 as T

// 分段控件（单选选项组）：多个选项并排，只能选一个，带滑动过渡动画
Item {
    id: root

    // 选项文本列表
    property var options: []
    // 当前选中索引
    property int currentIndex: 0
    // 选中变化信号
    signal activated(int index)

    // 最小选项宽度（每个选项的 padding 空间）
    property int itemPadding: 24

    implicitHeight: 28
    // 根据最长选项文本自动计算宽度，保证文本完整显示
    implicitWidth: {
        var maxW = 0
        for (var i = 0; i < options.length; i++) {
            var w = fontMetrics.advanceWidth(options[i]) + itemPadding
            if (w > maxW) maxW = w
        }
        return Math.max(maxW * options.length, 120)
    }

    // 文本测量
    FontMetrics {
        id: fontMetrics
        font.pixelSize: T.Theme.fontSizeMedium
        font.family: T.Theme.fontPrimary
    }

    // 容器背景（轨道）
    Rectangle {
        anchors.fill: parent
        radius: T.Theme.radiusMedium
        color: T.Theme.segmentTrack
    }

    // 滑动指示器（选中项滑块）
    Rectangle {
        id: indicator
        y: 2
        height: parent.height - 4
        radius: T.Theme.radiusMedium - 2
        color: T.Theme.segmentThumb
        width: (parent.width - 4) / root.options.length

        // 滑动动画
        Behavior on x {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }
    }

    // 选项按钮
    Row {
        anchors.fill: parent
        anchors.margins: 2

        Repeater {
            model: root.options.length

            Item {
                width: parent.width / root.options.length
                height: parent.height

                Text {
                    anchors.centerIn: parent
                    text: root.options[index]
                    font.pixelSize: T.Theme.fontSizeMedium
                    font.family: T.Theme.fontPrimary
                    font.weight: index === root.currentIndex ? T.Theme.fontWeightMedium : T.Theme.fontWeightRegular
                    color: index === root.currentIndex ? T.Theme.textPrimary : T.Theme.textSecondary
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        if (root.currentIndex !== index) {
                            root.currentIndex = index
                            updateIndicator()
                            root.activated(index)
                        }
                    }
                }
            }
        }
    }

    function updateIndicator() {
        indicator.x = 2 + root.currentIndex * ((root.width - 4) / root.options.length)
    }

    Component.onCompleted: {
        updateIndicator()
    }

    onCurrentIndexChanged: {
        updateIndicator()
    }
}
