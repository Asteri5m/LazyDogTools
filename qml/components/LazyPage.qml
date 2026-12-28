import QtQuick
import QtQuick.Layouts
import LazyDogTools.Theme 1.0 as T

// 按需页面：放在 StackLayout 中，首次切换到时才创建，之后保留到窗口销毁
// 用 sourceComponent 指定页面；未访问过时 item 为 null
Item {
    id: root

    property alias sourceComponent: loader.sourceComponent
    property alias active: loader.active
    readonly property alias item: loader.item
    readonly property bool isCurrentPage: StackLayout.isCurrentItem

    onIsCurrentPageChanged: {
        if (isCurrentPage)
            preload()
    }

    // 提前开始创建（例如光标停在对应的导航项上时）
    function preload() {
        loader.active = true
    }

    // 创建完成前先显示页面底色，避免露出窗口背景而闪烁
    Rectangle {
        anchors.fill: parent
        color: T.Theme.bgSurface
        visible: loader.status !== Loader.Ready
    }

    Loader {
        id: loader
        anchors.fill: parent
        active: false
        // 分批创建，避免首次切换时侧边栏动画卡顿
        asynchronous: true
        // 创建完再显示：半透明质感下，与占位底色重叠会使颜色变深
        visible: status === Loader.Ready
    }
}
