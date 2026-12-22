import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools.Theme 1.0 as T

// 弹簧滚动容器：阻尼比 1，带惯性速度，边界回弹
ScrollView {
    id: scroll

    clip: true
    ScrollBar.vertical.policy: ScrollBar.AsNeeded
    background: Rectangle { color: T.Theme.bgSurface }

    readonly property real pixelSnapDpr: Screen.devicePixelRatio

    // 把滚动内容顶边对齐到物理像素网格：高 DPI 下滚动时，若内容停留在
    // 亚像素位置，文字等纹理每帧都会被线性过滤重采样，出现滚动抖动。
    // 与列表的 pixelSnapOffset 相同，只修正垂直滚动方向。
    function pixelSnapOffset(flickable) {
        if (!flickable)
            return 0
        var dpr = scroll.pixelSnapDpr > 0 ? scroll.pixelSnapDpr : 1
        // Flickable 已挂在 ScrollView 内部且自身不参与位移，这里直接取它
        // 在场景中的基准位置，避免把 ScrollView 自身的位移算进基准。
        var baseY = flickable.mapToItem(null, 0, 0).y
        var top = (baseY - flickable.contentY) * dpr
        return (Math.round(top) - top) / dpr
    }

    // 像素对齐位移只作用在 Flickable 的 contentItem 上：
    // 不动 ScrollView 自身，滚动区域顶部就不会露出 1px 的空隙。
    property Translate contentSnap: Translate {
        y: scroll.pixelSnapOffset(scroll.contentItem)
    }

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
            // 将像素对齐位移应用到滚动内容，而不是 ScrollView 本身
            if (flick.contentItem)
                flick.contentItem.transform = [scroll.contentSnap]
        }
    }
}
