import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import LazyDogTools.Theme 1.0 as T

// 分隔线：左右都到头；按物理像素绘制，保证任意 DPI 下都精确 1 物理像素
Item {
    Layout.fillWidth: true
    implicitHeight: 1

    // 物理像素高度：逻辑像素 = 1 / devicePixelRatio
    property real physicalHeight: 1 / Screen.devicePixelRatio

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        y: Math.floor((parent.height - physicalHeight) / 2)
        height: physicalHeight
        color: T.Theme.separator
    }
}
