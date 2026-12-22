import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 弹簧滚动容器：阻尼比 1，带惯性速度，边界回弹
ScrollView {
    id: scroll

    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    // 配置内部 Flickable 的弹簧滚动行为
    // ScrollView 的 contentItem 即内部 Flickable
    Component.onCompleted: {
        var flick = scroll.contentItem
        if (flick) {
            // 边界回弹
            flick.boundsBehavior = Flickable.OvershootBounds
            // 惯性滚动减速度（越小惯性滑行越远，模拟低阻尼）
            flick.flickDeceleration = 1500
            // 最大惯性速度（带上手动速度）
            flick.maximumFlickVelocity = 4000
        }
    }
}
