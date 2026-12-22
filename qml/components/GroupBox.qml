import QtQuick
import QtQuick.Layouts
import Qt5Compat.GraphicalEffects
import LazyDogTools.Theme 1.0 as T

// 苹果风格分组卡片：圆角卡片，内容行之间用分隔线，边缘高光 + 柔化阴影
// 分组标题由页面在卡片上方放置灰色小字（iOS 设置结构）
Item {
    id: root

    default property alias content: column.data

    implicitHeight: card.implicitHeight
    implicitWidth: card.implicitWidth

    // 柔化阴影层（在卡片下方，用于区分边界）
    // 只以纯背景矩形 card 作为采样源并缓存阴影，避免把内部滚动的
    // ListView 子树每帧捕获到离屏纹理导致滚动内容抖动/掉帧
    DropShadow {
        anchors.fill: card
        source: card
        radius: 16
        samples: 17
        spread: 0.0
        color: T.Theme.isDark ? "#1E000000" : "#08000000"
        verticalOffset: 1
        cached: true
    }

    // 卡片本体（纯背景，不承载内容）
    Rectangle {
        id: card
        anchors.fill: parent
        radius: T.Theme.radiusLarge
        color: T.Theme.bgCard
        implicitHeight: column.implicitHeight
    }

    // 内容层独立于背景，避免被阴影效果的离屏捕获牵连
    ColumnLayout {
        id: column
        anchors.fill: card
        spacing: 0
    }
}
