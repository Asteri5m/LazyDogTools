import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 侧边栏导航：导航项列表 + 选中框滑动过渡动画
// 受控组件：currentIndex 由外部绑定，点击时发出 activate 信号
Rectangle {
    id: root

    // 导航项数据模型
    property var model: []
    // 当前选中索引（由外部绑定）
    property int currentIndex: 0
    // 激活信号（点击导航项时发出）
    signal activate(int index)
    // 光标在未选中的导航项上短暂停留时发出，可用于提前加载页面
    signal preloadRequested(int index)

    color: T.Theme.bgSurface

    // 滑动指示器（绝对定位，在选中项之间平滑滑动）
    Rectangle {
        id: indicator
        x: T.Theme.marginMedium
        y: T.Theme.marginMedium
        width: parent.width - T.Theme.marginMedium - T.Theme.marginSmall
        height: T.Theme.navItemHeight
        radius: T.Theme.radiusMedium
        color: T.Theme.accent
        z: 0

        Behavior on y {
            NumberAnimation {
                duration: 250
                easing.type: Easing.OutCubic
            }
        }
    }

    // 导航项列表
    Column {
        id: column
        anchors.fill: parent
        anchors.topMargin: T.Theme.marginMedium
        anchors.leftMargin: T.Theme.marginMedium
        anchors.rightMargin: T.Theme.marginSmall
        spacing: 2

        Repeater {
            model: root.model

            delegate: NavItem {
                id: navItem
                width: column.width
                iconSource: modelData.icon
                label: modelData.name
                checked: index === root.currentIndex
                z: 1
                onClicked: root.activate(index)

                // 短暂停留才触发，光标只是划过时不加载
                Timer {
                    interval: 60
                    running: navItem.hovered && !navItem.checked
                    onTriggered: root.preloadRequested(index)
                }
            }
        }
    }

    // 更新指示器位置到当前选中项
    function updateIndicator() {
        indicator.y = T.Theme.marginMedium + root.currentIndex * (T.Theme.navItemHeight + column.spacing)
    }

    Component.onCompleted: {
        updateIndicator()
    }

    // currentIndex 变化时同步指示器（触发滑动动画）
    onCurrentIndexChanged: {
        updateIndicator()
    }
}
