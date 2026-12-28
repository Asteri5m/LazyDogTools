import QtQuick
import QtQuick.Window
import LazyDogTools 1.0

// 按需窗口：打开时才创建，关闭后销毁，释放界面与显卡资源
// 窗口可声明 keepAlive 属性，为 true 时关闭后暂不销毁（例如有未提交的内容）
QtObject {
    id: root

    // 窗口 QML 文件（使用 Qt.resolvedUrl 指定）
    property url source
    // 关闭后多久销毁；期间重新打开会直接复用
    property int releaseDelay: 1000
    // 创建窗口时传入的初始属性
    property var initialProperties: ({})
    // 当前窗口，未创建或已销毁时为 null
    property var window: null

    // 重新创建时恢复上次的位置与大小；尺寸随内容变化的弹窗不要启用，否则会覆盖其尺寸绑定
    property bool restoreGeometry: false

    // 上次关闭时的位置与大小
    property rect lastGeometry: Qt.rect(0, 0, 0, 0)
    property bool lastMaximized: false

    // 窗口已销毁
    signal released()

    function create() {
        if (window)
            return window

        var component = Qt.createComponent(source)
        if (component.status !== Component.Ready) {
            console.error("窗口加载失败:", component.errorString())
            return null
        }

        var restore = restoreGeometry && lastGeometry.width > 0
        var properties = Object.assign({}, initialProperties)
        if (restore) {
            properties.width = lastGeometry.width
            properties.height = lastGeometry.height
        }

        var created = component.createObject(root, properties)
        if (!created) {
            console.error("窗口创建失败:", component.errorString())
            return null
        }
        if (restore) {
            // 原生窗口创建时会按系统边框换算几何，创建后再设置一次才准确
            created.width = lastGeometry.width
            created.height = lastGeometry.height
            // 显示器布局变化后，不恢复到屏幕之外
            if (AcrylicBackend.isOnScreen(lastGeometry)) {
                created.x = lastGeometry.x
                created.y = lastGeometry.y
            }
            if (lastMaximized)
                created.toggleFramelessMaximized()
        }
        window = created
        return created
    }

    // 显示并激活窗口
    function open() {
        var target = create()
        if (!target)
            return null
        AcrylicBackend.prepareWindow(target)
        AcrylicBackend.revealWhenReady(target)
        target.visible = true
        // 已最小化时还原，否则从托盘打开时看起来没有反应
        if (target.visibility === Window.Minimized)
            target.showNormal()
        target.requestActivate()
        return target
    }

    function close() {
        if (window && window.visible)
            window.close()
    }

    property Connections windowConnections: Connections {
        target: root.window
        function onVisibleChanged() {
            if (root.window.visible)
                return
            root.lastGeometry = AcrylicBackend.normalGeometry(root.window)
            root.lastMaximized = root.window.framelessMaximized === true
        }
    }

    property Timer releaseTimer: Timer {
        interval: root.releaseDelay
        running: !!root.window && !root.window.visible && root.window.keepAlive !== true
        onTriggered: {
            var target = root.window
            root.window = null
            target.destroy()
            root.collectTimer.restart()
            root.released()
        }
    }

    // 窗口销毁后回收其脚本对象
    property Timer collectTimer: Timer {
        interval: 200
        onTriggered: gc()
    }
}
