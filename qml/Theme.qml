import QtQuick
import LazyDogTools 1.0

pragma Singleton

// 主题单例：从 ThemeManager 读取动态配色，供所有 QML 组件绑定使用
// 采用苹果设计标准（Apple Human Interface Guidelines）的色彩与尺寸体系
QtObject {
    // ============ 动态主色 / 强调色（随 ThemeManager 实时变化） ============
    // 原始主色（供深色背景/卡片匹配等内部使用）
    property color accentRaw: ThemeManager.primaryColor
    property color accentSecondary: ThemeManager.accentColor
    // 强调色（主色）：深色模式下较亮的主色自动调暗，避免刺眼
    property color accent: {
        var c = accentRaw
        if (isDark && c.hslLightness > 0.55)
            return Qt.darker(c, 1.22)
        return c
    }
    // hover/pressed 基于 accent 派生（属性绑定，随主色变化自动更新）
    property color accentHover: Qt.lighter(accent, 1.15)
    property color accentPressed: Qt.darker(accent, 1.10)

    // 亚克力 / 卡片透明度
    property bool acrylicEnabled: ThemeManager.acrylicEnabled
    property int acrylicOpacity: ThemeManager.acrylicOpacity
    property int cardOpacity: ThemeManager.cardOpacity

    // 背景质感（默认纯色 / Mica / Mica Alt / 亚克力）
    property string backgroundTexture: ThemeManager.backgroundTexture
    // 是否启用系统背景材质（非“默认”时使用 Windows 系统材质透出）
    readonly property bool hasSystemBackdrop: backgroundTexture !== "默认"
    // 窗口本身保持透明，由内容层按材质决定叠加透明度
    readonly property color windowColor: "transparent"

    // ============ 苹果设计色彩体系 ============
    // 是否深色模式（由 ThemeManager 根据主题模式 + 系统主题决定）
    readonly property bool isDark: ThemeManager.isDarkMode

    // 背景色调：默认 / 跟随主色调 / 预设颜色
    // 生成柔和背景（浅色：主色混大量白）
    function tintedBackground(baseColor) {
        return Qt.rgba(baseColor.r * 0.10 + 0.90,
                       baseColor.g * 0.10 + 0.90,
                       baseColor.b * 0.10 + 0.90, 1.0)
    }

    // 当前背景色调对应的主色（无则为空）
    function toneColor() {
        if (ThemeManager.backgroundTone === "跟随主色调")
            return ThemeManager.primaryColor
        var names = ThemeManager.presetNames()
        var idx = names.indexOf(ThemeManager.backgroundTone)
        if (idx > 0)
            return ThemeManager.presetPrimaryColorList()[idx]
        return null
    }

    // 根据背景色调决定分组背景色
    property color bgGroup: {
        if (isDark) {
            // 深色：跟随主色调用当前主色深色背景；预设名用对应深色背景；默认中性深灰
            if (ThemeManager.backgroundTone === "跟随主色调")
                return ThemeManager.darkBackground
            if (ThemeManager.backgroundTone === "默认")
                return "#101012"
            return ThemeManager.darkBackgroundFor(ThemeManager.backgroundTone)
        }
        var c = toneColor()
        if (c)
            return tintedBackground(c)
        return "#F2F2F7"
    }
    // 卡片背景
    property color bgCard: {
        if (isDark) {
            if (ThemeManager.backgroundTone === "跟随主色调")
                return ThemeManager.darkCard
            if (ThemeManager.backgroundTone === "默认")
                return "#18191B"
            return ThemeManager.darkCardFor(ThemeManager.backgroundTone)
        }
        return "#FFFFFF"
    }
    // 浮层背景（overlay：菜单、下拉弹窗、工具提示）
    property color bgOverlay: isDark ? "#222326" : "#FFFFFF"
    // 页面/标题栏/侧栏表面色：默认纯色，启用系统背景材质后叠加半透明主题色调
    readonly property real backdropTintAlpha: {
        switch (backgroundTexture) {
        case "Mica": return isDark ? 0.58 : 0.55
        case "Mica Alt": return isDark ? 0.46 : 0.44
        case "亚克力": return isDark ? 0.32 : 0.28
        default: return 1.0
        }
    }
    property color bgSurface: {
        if (!hasSystemBackdrop)
            return bgGroup
        return Qt.rgba(bgGroup.r, bgGroup.g, bgGroup.b, backdropTintAlpha)
    }
    // 窗口背景（ground）
    property color bgWindow: bgSurface

    // 文本层级（ink 派生，深色刻意低于纯白）
    property color textPrimary: isDark ? "#CDD0D5" : "#111827"      // 主文字（ink）
    property color textSecondary: isDark ? "#9EA2A8" : "#6B7280"    // 次级文字（ink@77%）
    property color textTertiary: isDark ? "#7A7D82" : "#AAAAAA"     // 三级文字/占位（ink@58%）
    property color textOnAccent: "#FFFFFF"                          // 强调色上的文字

    // 分隔线（line，深色用亮色对比，浅色柔和）
    property color separator: isDark ? "#4A4D53" : "#E5E5EA"        // 列表分隔线（深色亮灰）
    property color separatorOpaque: isDark ? "#5A5D63" : "#C6C6C8"  // 深分隔线

    // 填充色（控件填充，深色比卡片略亮、比浮层暗，柔和区分）
    property color fillTertiary: isDark ? "#1E1F21" : "#F2F2F7"     // 控件填充（比卡片略亮）
    property color fillSecondary: isDark ? "#26272A" : "#E9E9EB"    // 填充（hover，比 fillTertiary 亮）

    // 控件交互色
    property color controlHover: isDark ? "#26272A" : "#E2E2E7"      // hover（比默认亮）
    property color controlDisabled: isDark ? "#17181A" : "#F0F0F3"   // 禁用更暗（接近卡片）

    // 分段控件（选项组）
    property color segmentTrack: isDark ? "#0B0B0C" : "#E9E9EB"      // 轨道（黑@22%，最暗）
    property color segmentThumb: isDark ? "#1E1F21" : "#FFFFFF"      // 选中项滑块（比轨道亮）

    // 状态色
    property color danger: isDark ? "#F07A8C" : "#FF3B30"           // 红色（危险操作）
    property color switchOff: isDark ? "#39393D" : "#C7C7CC"        // 开关关闭态

    // 阴影（苹果柔和阴影）
    property color shadowColor: "#1A000000"

    // ============ 标题栏按钮（参考 Arke 设计） ============
    property color titlebarWash: isDark ? "#1FFFFFFF" : "#141B1B1B"       // hover 中性叠色
    property color titlebarWashStrong: isDark ? "#2EFFFFFF" : "#1F1B1B1B" // 按下叠色
    property color titlebarClose: "#E81123"        // 关闭按钮 hover 红色（Windows 风格）
    property color titlebarClosePressed: "#C50F1F"
    readonly property int titlebarHeight: 32

    // ============ 尺寸体系（苹果 8pt 网格） ============
    readonly property int radiusSmall: 6
    readonly property int radiusMedium: 10       // 控件圆角
    readonly property int radiusLarge: 12        // 卡片圆角
    readonly property int radiusXLarge: 16

    readonly property int paddingSmall: 4
    readonly property int paddingMedium: 8
    readonly property int paddingLarge: 12
    readonly property int paddingXLarge: 16

    readonly property int marginTiny: 4
    readonly property int marginSmall: 8
    readonly property int marginMedium: 12
    readonly property int marginLarge: 16
    readonly property int marginXLarge: 20

    // 导航栏
    readonly property int sidebarWidth: 168      // 侧边栏宽度（含文字）
    readonly property int navItemHeight: 32      // 导航项高度

    // 列表行高
    readonly property int rowHeight: 40

    // ============ 字体 ============
    // 主字体跟随 ThemeManager 设置
    readonly property string fontPrimary: ThemeManager.fontFamily
    readonly property string fontDefault: "Microsoft YaHei UI"

    // 字号缩放因子（小/中/大）
    readonly property real fontScale: ThemeManager.fontSize === "小" ? 0.88
                                    : ThemeManager.fontSize === "大" ? 1.12
                                    : 1.0

    readonly property int fontSizeSmall: Math.round(11 * fontScale)
    readonly property int fontSizeMedium: Math.round(13 * fontScale)   // 正文
    readonly property int fontSizeLarge: Math.round(15 * fontScale)    // 标题
    readonly property int fontSizeXLarge: Math.round(17 * fontScale)   // 大标题
    readonly property int fontSizeXXLarge: Math.round(22 * fontScale)  // 页面标题

    // 字重（深色模式下白色文字显得细，提升一档纠正）
    readonly property int fontWeightRegular: isDark ? Font.Medium : Font.Normal
    readonly property int fontWeightMedium: isDark ? Font.DemiBold : Font.Medium
    readonly property int fontWeightSemibold: isDark ? Font.Bold : Font.DemiBold
}
