import QtQuick
import LazyDogTools 1.0
import LazyDogTools.Theme 1.0 as T
import "components" as C

// 程序根对象：常驻后台，只负责按需创建和销毁各个窗口
Item {
    id: root

    // 首选项窗口
    C.LazyWindow {
        id: prefsWindow
        source: Qt.resolvedUrl("PrefsWindow.qml")
        onReleased: trimTimer.restart()
        restoreGeometry: true
    }

    // 音频助手窗口
    C.LazyWindow {
        id: audioHelperWindow
        source: Qt.resolvedUrl("AudioHelperWindow.qml")
        onReleased: trimTimer.restart()
        restoreGeometry: true
    }

    // 电量助手窗口
    C.LazyWindow {
        id: batteryHelperWindow
        source: Qt.resolvedUrl("BatteryHelperWindow.qml")
        onReleased: trimTimer.restart()
        restoreGeometry: true
    }

    // 电量助手悬浮窗
    C.LazyWindow {
        id: batteryFloatWindow
        source: Qt.resolvedUrl("BatteryFloatWindow.qml")
        onReleased: trimTimer.restart()
        // 设备短暂离线时不反复创建
        releaseDelay: 5000
        initialProperties: ({ anchorHost: batteryHelperWindow })
    }

    // 单词助手窗口
    C.LazyWindow {
        id: wordHelperWindow
        source: Qt.resolvedUrl("WordHelperWindow.qml")
        onReleased: trimTimer.restart()
        restoreGeometry: true
    }

    // 单词助手复习弹窗
    C.LazyWindow {
        id: wordPopupWindow
        source: Qt.resolvedUrl("WordPopupWindow.qml")
        onReleased: trimTimer.restart()
    }

    // 单词助手划词翻译
    C.LazyWindow {
        id: wordQuickWindow
        source: Qt.resolvedUrl("WordQuickWindow.qml")
        onReleased: trimTimer.restart()
        // 连续划词时复用窗口，避免每次选中文字都重新创建
        releaseDelay: 60000
    }

    // 窗口销毁后把空闲内存归还系统；延迟几秒，避免连续开关窗口时反复整理
    Timer {
        id: trimTimer
        interval: 5000
        onTriggered: {
            // 仍有窗口在使用时不整理，等它关闭后会重新计时
            var windows = [prefsWindow, audioHelperWindow, batteryHelperWindow, wordHelperWindow]
            if (!windows.some(item => item.window && item.window.visible))
                AcrylicBackend.trimMemory()
        }
    }

    Component.onCompleted: {
        // 默认隐藏启动，仅显示托盘图标
        updateAcrylic()
        updateBatteryFloat()
    }

    function updateAcrylic() {
        AcrylicBackend.backdropType = T.Theme.backgroundTexture
        AcrylicBackend.darkMode = T.Theme.isDark
        AcrylicBackend.opacity = T.Theme.acrylicOpacity
    }

    // 需要显示时创建悬浮窗；创建后由悬浮窗自行决定显示或隐藏
    function updateBatteryFloat() {
        if (!batteryFloatWindow.window && BatteryHelper.active
                && BatteryHelper.queryConfig("悬浮窗") === "true"
                && BatteryHelper.floatingDevices().length > 0)
            batteryFloatWindow.create()
    }

    // 主题变化时刷新背景材质
    Connections {
        target: ThemeManager
        function onThemeChanged() { root.updateAcrylic() }
        function onBackgroundTextureChanged() { root.updateAcrylic() }
        function onIsDarkModeChanged() { root.updateAcrylic() }
        function onAcrylicEnabledChanged() { root.updateAcrylic() }
        function onAcrylicOpacityChanged() { root.updateAcrylic() }
    }

    // 首选项展示请求（托盘点击）
    Connections {
        target: Settings
        function onShowWindowRequested() { prefsWindow.open() }
        function onUpdateDialogRequested(title, version, changelog, actionText, allowLater) {
            // 手动从托盘“检查更新”检测到新版本时窗口可能尚未打开，先展示窗口再弹窗
            var window = prefsWindow.window && prefsWindow.window.visible
                         ? prefsWindow.window : prefsWindow.open()
            if (window)
                window.showUpdate(title, version, changelog, actionText, allowLater)
        }
        function onUpdateCompleteRequested(version, changelog) {
            // 更新完成后的“立即体验”提示需要窗口可见
            var window = prefsWindow.window && prefsWindow.window.visible
                         ? prefsWindow.window : prefsWindow.open()
            if (window)
                window.showUpdateComplete(version, changelog)
        }
    }

    // 音频助手展示请求；工具被停用时关闭已打开的窗口
    Connections {
        target: AudioHelper
        function onShowWindowRequested() { audioHelperWindow.open() }
        function onHideWindowRequested() { audioHelperWindow.close() }
    }

    // 电量助手展示请求
    Connections {
        target: BatteryHelper
        function onShowWindowRequested() { batteryHelperWindow.open() }
        function onHideWindowRequested() { batteryHelperWindow.close() }
        function onDevicesChanged() { root.updateBatteryFloat() }
        function onConfigChanged(key, value) { root.updateBatteryFloat() }
        function onActiveChanged() { root.updateBatteryFloat() }
    }

    // 单词助手展示请求
    Connections {
        target: WordHelper
        function onShowWindowRequested() {
            var window = wordHelperWindow.open()
            if (window)
                window.focusInput()
        }
        function onHideWindowRequested() { wordHelperWindow.close() }
        function onReviewRequested(item) {
            var window = wordPopupWindow.create()
            if (window)
                window.present(item)
        }
        function onQuickChanged() {
            // 创建后由划词窗口根据状态自行显示或隐藏
            if ((WordHelper.quick.state || "hidden") !== "hidden")
                wordQuickWindow.create()
        }
    }
}
