/**
 * @file platform/AcrylicBackend.cpp
 * @author Asteri5m
 * @date 2026-12-18
 * @brief 亚克力效果后端实现
 */

#include "AcrylicBackend.h"
#include <QDebug>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QResizeEvent>
#include <QScreen>
#include <QTimer>
#include <QVariant>

#include <dwmapi.h>
#include <windowsx.h>
#pragma comment(lib, "dwmapi.lib")

#define DWMWA_USE_HOSTBACKDROPBRUSH 17
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#define DWMWA_SYSTEMBACKDROP_TYPE 38
#define DWMSBT_AUTO 0
#define DWMSBT_NONE 1
#define DWMSBT_MAINWINDOW 2        // Mica
#define DWMSBT_TRANSIENTWINDOW 3   // 亚克力
#define DWMSBT_TABBEDWINDOW 4      // Mica Alt

// 圆角属性（Windows 11 22000+）
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#define DWMWA_BORDER_COLOR 34
#define DWMWCP_DEFAULT 0
#define DWMWCP_DONOTROUND 1
#define DWMWCP_ROUND 2
#define DWMWCP_ROUNDSMALL 3

AcrylicBackend::AcrylicBackend(QObject *parent)
    : QObject(parent)
{
    HMODULE lib = LoadLibraryW(L"dwmapi.dll");
    if (lib) {
        mDwmSetWindowAttribute = reinterpret_cast<DwmSetWindowAttributeFunc>(
            GetProcAddress(lib, "DwmSetWindowAttribute"));
    }
}

AcrylicBackend &AcrylicBackend::instance()
{
    static AcrylicBackend inst;
    return inst;
}

QRect AcrylicBackend::windowAvailableGeometry(QWindow *window) const
{
    QScreen *screen = window ? window->screen() : nullptr;
    if (window && (!window->isVisible() || !screen)) {
        // 隐藏或尚未显示的窗口 screen() 可能回退到主屏，按最近一次几何位置判断所在屏幕
        const QRect frame = window->geometry();
        if (frame.isValid()) {
            if (QScreen *at = QGuiApplication::screenAt(frame.center()))
                screen = at;
        }
    }
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect();
}

void AcrylicBackend::trimMemory() const
{
    // 释放所有堆的缓存
    HEAP_OPTIMIZE_RESOURCES_INFORMATION info{HEAP_OPTIMIZE_RESOURCES_CURRENT_VERSION, 0};
    HeapSetInformation(nullptr, HeapOptimizeResources, &info, sizeof(info));
    // 只压缩进程默认堆；其他堆归系统和驱动所有，可能正被其他线程使用或销毁
    HeapCompact(GetProcessHeap(), 0);
}

QRect AcrylicBackend::availableGeometryAt(const QRect &geometry) const
{
    QScreen *screen = geometry.isValid() ? QGuiApplication::screenAt(geometry.center()) : nullptr;
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect();
}

bool AcrylicBackend::isOnScreen(const QRect &geometry) const
{
    return geometry.isValid()
            && QGuiApplication::screenAt(QPoint(geometry.center().x(), geometry.top() + 16));
}

QRect AcrylicBackend::normalGeometry(QWindow *window) const
{
    if (!window)
        return QRect();
    if (window->property("_acrylicCustomMaximized").toBool()) {
        const QRect normal = window->property("_acrylicNormalGeometry").toRect();
        if (normal.isValid())
            return normal;
    }
    return window->geometry();
}

static inline HWND acrylicHwnd(QWindow *window)
{
    return (window && window->handle()) ? reinterpret_cast<HWND>(window->winId()) : nullptr;
}

// 判断边界外 1px 的点是否不会落到另一台显示器上（任务栏区域、屏幕外或本显示器均可）
static bool acrylicCanExtendToMonitorPoint(HMONITOR mon, int x, int y)
{
    POINT pt{ x, y };
    HMONITOR hit = MonitorFromPoint(pt, MONITOR_DEFAULTTONULL);
    return !hit || hit == mon;
}

// 亚克力窗口的某条边与工作区边界完全重合时，DWM 会间歇性在模糊与纯色回退之间切换；
// 将贴住工作区的边向边界外多延伸 1px（隐藏于任务栏后或屏幕外，不改变可见区域）
static bool acrylicExtendBoundaryRect(RECT &rc)
{
    HMONITOR mon = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!mon || !GetMonitorInfoW(mon, &mi))
        return false;

    const RECT work = mi.rcWork;
    const int midX = rc.left + (rc.right - rc.left) / 2;
    const int midY = rc.top + (rc.bottom - rc.top) / 2;
    bool changed = false;

    if (rc.top == work.top && acrylicCanExtendToMonitorPoint(mon, midX, rc.top - 1)) {
        rc.top -= 1;
        changed = true;
    }
    if (rc.bottom == work.bottom && acrylicCanExtendToMonitorPoint(mon, midX, rc.bottom)) {
        rc.bottom += 1;
        changed = true;
    }
    if (rc.left == work.left && acrylicCanExtendToMonitorPoint(mon, rc.left - 1, midY)) {
        rc.left -= 1;
        changed = true;
    }
    if (rc.right == work.right && acrylicCanExtendToMonitorPoint(mon, rc.right, midY)) {
        rc.right += 1;
        changed = true;
    }
    return changed;
}

void AcrylicBackend::registerNativeHandle(QWindow *window, HWND hwnd)
{
    if (!window || !hwnd)
        return;

    const quintptr key = reinterpret_cast<quintptr>(hwnd);
    if (!mAttachedHandles.contains(key))
        mAttachedHandles.append(key);

    // 原生窗口重建后恢复该窗口的边框缩放登记
    if (m_framelessResizeWindows.contains(window)
        && !m_framelessResizeHandles.contains(key))
        m_framelessResizeHandles.append(key);

    if (!m_nativeFilterInstalled && QCoreApplication::instance()) {
        QCoreApplication::instance()->installNativeEventFilter(this);
        m_nativeFilterInstalled = true;
    }
}

void AcrylicBackend::setupNativeWindow(QWindow *window)
{
    if (!window || window->handle())
        return;

    // 在原生窗口创建前抵消 Qt 计算出的系统边框边距：
    // 窗口在创建时带有标准框架样式，但会由 WM_NCCALCSIZE 裁掉，
    // 若不抵消，Qt 会把外框尺寸加上一整套标题栏/边框，导致内容与窗口尺寸不一致
    const qreal dpr = window->devicePixelRatio();
    const DWORD dpi = DWORD(qRound(96.0 * dpr));
    RECT frameRect = { 0, 0, 0, 0 };
    if (AdjustWindowRectExForDpi(&frameRect, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi)) {
        const QMargins frameMargins(qAbs(frameRect.left), qAbs(frameRect.top),
                                    qAbs(frameRect.right), qAbs(frameRect.bottom));
        if (!frameMargins.isNull()) {
            window->setProperty(
                "_q_windowsCustomMargins",
                QVariant::fromValue(QMargins(-frameMargins.left(), -frameMargins.top(),
                                             -frameMargins.right(), -frameMargins.bottom())));
        }
    }

    // 强制创建原生窗口并登记句柄（由本类处理无边框客户区与命中测试）
    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    registerNativeHandle(window, hwnd);

    applyToWindow(window);
}

void AcrylicBackend::prepareWindow(QWindow *window)
{
    if (!window || window->handle())
        return;

    // 窗口关闭后原生窗口已销毁，重新显示时先以隐藏状态创建原生窗口并配置材质，
    // 再交由 QML 显示，保证边框边距与客户区尺寸一致
    setupNativeWindow(window);
    if (window->property("_acrylicCustomMaximized").toBool())
        setMaximized(window, true);
    else
        setRoundedCorners(window, true);
}

void AcrylicBackend::revealWhenReady(QWindow *window)
{
    auto *quick = qobject_cast<QQuickWindow *>(window);
    if (mBackdropType != "亚克力" || !quick || window->isVisible()
        || !acrylicHwnd(window) || !mDwmSetWindowAttribute)
        return;

    // 每次重新获取句柄：等待期间窗口可能被关闭，原生窗口随之销毁
    const auto setAttribute = [this, window](DWORD attribute, BOOL enabled) {
        if (HWND hwnd = acrylicHwnd(window))
            mDwmSetWindowAttribute(hwnd, attribute, &enabled, sizeof(enabled));
    };

    // 等待期间再次打开时，取消上一次的等待
    const QString contextName = QStringLiteral("_acrylicReveal");
    delete window->findChild<QObject *>(contextName, Qt::FindDirectChildrenOnly);
    auto *context = new QObject(window);
    context->setObjectName(contextName);

    // 跳过打开动画，并在首帧完成前隐藏画面（窗口仍会正常渲染）
    setAttribute(DWMWA_TRANSITIONS_FORCEDISABLED, TRUE);
    setAttribute(DWMWA_CLOAK, TRUE);

    const auto reveal = [context, setAttribute]() {
        setAttribute(DWMWA_CLOAK, FALSE);
        // 显示稳定后恢复系统动画，关闭和最小化不受影响
        QTimer::singleShot(300, context, [context, setAttribute]() {
            setAttribute(DWMWA_TRANSITIONS_FORCEDISABLED, FALSE);
            context->deleteLater();
        });
    };
    connect(quick, &QQuickWindow::frameSwapped, context, reveal, Qt::SingleShotConnection);
    // 首帧迟迟没有完成时也要显示，避免窗口一直不可见
    QTimer::singleShot(1000, context, reveal);
}

void AcrylicBackend::syncContentSize(QWindow *window, const QSize &targetSize)
{
    if (!window || !targetSize.isValid())
        return;
    // 延迟同步期间窗口可能已最大化，不能再改回常规尺寸
    if (window->property("_acrylicCustomMaximized").toBool())
        return;

    const QVariant targetPosVar = window->property("_acrylicTargetPos");
    const QPoint targetPos = targetPosVar.isValid() ? targetPosVar.toPoint() : window->position();
    if (window->size() != targetSize)
        window->resize(targetSize);
    if (targetPosVar.isValid() && window->position() != targetPos)
        window->setPosition(targetPos);

    if (auto *quick = qobject_cast<QQuickWindow *>(window)) {
        // 固定尺寸窗口的 resize 不会产生尺寸变化，直接派发一次 resize 事件，
        // 让 Qt Quick 渲染循环按正确尺寸重设渲染表面并同步 contentItem
        QResizeEvent resizeEvent(targetSize, targetSize);
        QCoreApplication::sendEvent(quick, &resizeEvent);
        // Qt Quick 的 Overlay 用 contentItem 与 QWindow 的尺寸差计算居中偏移，
        // 同步窗口尺寸的瞬间两者可能暂时不一致，导致 Overlay 偏移、弹窗错位及
        // 遮罩在右侧/底部缺失；强制触发一次 contentItem 尺寸变化以重新定位 Overlay
        if (QQuickItem *content = quick->contentItem()) {
            const QSizeF target(targetSize);
            if (content->size() == target)
                content->setSize(target + QSizeF(1.0, 1.0));
            content->setSize(target);
        }
        // 请求重绘一帧，确保渲染表面按修正后的尺寸重建
        quick->update();
    }
}

void AcrylicBackend::scheduleContentSizeSync(QWindow *window, const QSize &targetSize)
{
    if (!window || !targetSize.isValid())
        return;

    // 原生窗口创建时 Qt 会先按默认非客户区尺寸计算一次几何信息，
    // 随后再恢复为正确尺寸；因此在事件循环中（以及稍后再补一次）同步，
    // 促使 Qt 派发 resize 事件并修正渲染表面与 contentItem
    QTimer::singleShot(0, window, [this, window, targetSize]() {
        syncContentSize(window, targetSize);
    });
    QTimer::singleShot(100, window, [this, window, targetSize]() {
        syncContentSize(window, targetSize);
    });
}

void AcrylicBackend::attach(QWindow *window)
{
    if (!window)
        return;

    // 清理已销毁窗口留下的空指针
    mWindows.removeIf([](const QPointer<QWindow> &w) { return w.isNull(); });
    m_framelessResizeWindows.removeIf([](const QPointer<QWindow> &w) { return w.isNull(); });

    bool exists = false;
    for (const auto &w : mWindows) {
        if (w == window) {
            exists = true;
            break;
        }
    }
    if (!exists)
        mWindows.append(window);

    // 记录 QML 设定的尺寸：原生窗口创建时 Qt 会按默认非客户区尺寸
    // 计算一次客户区大小，这里在样式处理完成后恢复为正确的内容尺寸。
    // 初始位置由窗口系统/父窗口居中决定，首次显示时不强制覆盖，
    // 关闭时再记录当前位置，供重建原生窗口后恢复
    const QSize initialSize = window->size();
    if (initialSize.isValid())
        window->setProperty("_acrylicTargetSize", initialSize);
    window->setProperty("_acrylicTargetPos", QVariant());

    setupNativeWindow(window);
    applyToWindow(window);
    scheduleContentSizeSync(window, initialSize);

    if (!window->property("_acrylicVisibilityHooked").toBool()) {
        window->setProperty("_acrylicVisibilityHooked", true);
        connect(window, &QWindow::visibleChanged, this, [this, window](bool visible) {
            if (!visible) {
                // 窗口关闭前记录当前逻辑尺寸与位置，供重新创建原生窗口后恢复
                // 自定义最大化状态由 applyCustomMaximizedGeometry 按工作区重新铺满
                if (!window->property("_acrylicCustomMaximized").toBool()) {
                    const QSize currentSize = window->size();
                    if (currentSize.isValid())
                        window->setProperty("_acrylicTargetSize", currentSize);
                    window->setProperty("_acrylicTargetPos", window->position());
                }
                return;
            }

            // 原生窗口可能已被重建（关闭后再次打开），重新应用材质并同步几何
            applyToWindow(window);
            if (window->property("_acrylicCustomMaximized").toBool()) {
                applyCustomMaximizedGeometry(window);
                if (auto *quick = qobject_cast<QQuickWindow *>(window))
                    quick->update();
                return;
            }
            QSize targetSize = window->property("_acrylicTargetSize").toSize();
            if (!targetSize.isValid())
                targetSize = window->size();
            scheduleContentSizeSync(window, targetSize);
        });
    }

    if (!window->property("_acrylicGeometryHooked").toBool()) {
        window->setProperty("_acrylicGeometryHooked", true);
        const auto onGeometryChanged = [this, window]() {
            scheduleMaximizedValidation(window);
            scheduleBoundaryExpansion(window);
        };
        connect(window, &QWindow::xChanged, this, onGeometryChanged);
        connect(window, &QWindow::yChanged, this, onGeometryChanged);
        connect(window, &QWindow::widthChanged, this, onGeometryChanged);
        connect(window, &QWindow::heightChanged, this, onGeometryChanged);
    }

    // 默认启用圆角 + 系统阴影
    setRoundedCorners(window, true);
}

bool AcrylicBackend::toggleMaximized(QWindow *window)
{
    if (!window)
        return false;

    const bool currentlyMaximized = window->property("_acrylicCustomMaximized").toBool();
    if (!currentlyMaximized) {
        const QScreen *screen = window->screen();
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (!screen)
            return false;

        const QRect available = screen->availableGeometry();
        window->setProperty("_acrylicNormalGeometry", window->geometry());
        window->setProperty("_acrylicMaximizedNativeRect", QVariant());
        window->setProperty("_acrylicCustomMaximized", true);
        window->setGeometry(available);
        applyCustomMaximizedGeometry(window);
        return true;
    }

    const QRect normal = window->property("_acrylicNormalGeometry").toRect();
    window->setProperty("_acrylicCustomMaximized", false);
    window->setProperty("_acrylicMaximizedNativeRect", QVariant());
    setMaximized(window, false);
    if (normal.isValid())
        window->setGeometry(normal);
    return false;
}

bool AcrylicBackend::restoreMaximizedForDrag(QWindow *window, qreal localX, qreal localY)
{
    if (!window || !window->property("_acrylicCustomMaximized").toBool())
        return false;

    const QRect normal = window->property("_acrylicNormalGeometry").toRect();
    const QRect current = window->geometry();
    window->setProperty("_acrylicCustomMaximized", false);
    window->setProperty("_acrylicMaximizedNativeRect", QVariant());
    setMaximized(window, false);
    if (normal.isValid()) {
        // 类似系统窗口还原：光标在标题栏中的水平相对位置映射到还原后的窗口宽度，
        // 垂直方向保持光标在标题栏内的原偏移，随后继续由系统拖动移动窗口
        const qreal fraction = current.width() > 0
                ? qBound(0.0, localX / current.width(), 1.0) : 0.5;
        const double px = double(current.x()) + localX - fraction * normal.width();
        QPoint pos(qRound(px), current.y());
        if (const QScreen *screen = window->screen() ? window->screen()
                                                     : QGuiApplication::primaryScreen()) {
            const QRect available = screen->availableGeometry();
            const int minX = available.left();
            const int maxX = qMax(minX, available.right() - normal.width() + 1);
            pos.setX(qBound(minX, pos.x(), maxX));
            pos.setY(qBound(available.top(), pos.y(), available.bottom() - normal.height() + 1));
        }
        window->setGeometry(QRect(pos, normal.size()));
    }
    return false;
}

void AcrylicBackend::applyCustomMaximizedGeometry(QWindow *window)
{
    if (!window)
        return;

    setMaximized(window, true);

    HWND hwnd = acrylicHwnd(window);
    if (!hwnd)
        return;

    MONITORINFO mi;
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi))
        return;

    // QScreen 使用逻辑像素，高 DPI 下取整可能造成 1px 偏差；
    // 原生窗口创建前已抵消系统边框，这里按显示器工作区的物理像素精确铺满，
    // 底边向屏幕外多延伸 1px；亚克力下其余贴工作区边界由 acrylicExtendBoundaryRect 外扩
    RECT rc{ mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom + 1 };
    acrylicExtendBoundaryRect(rc);
    SetWindowPos(hwnd, nullptr,
                 rc.left, rc.top,
                 rc.right - rc.left, rc.bottom - rc.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);

    RECT actual{};
    if (GetWindowRect(hwnd, &actual)) {
        window->setProperty(
            "_acrylicMaximizedNativeRect",
            QRect(actual.left, actual.top,
                  actual.right - actual.left, actual.bottom - actual.top));
    }
}

void AcrylicBackend::scheduleBoundaryExpansion(QWindow *window)
{
    if (!window)
        return;

    if (window->property("_acrylicBoundaryPending").toBool())
        return;

    window->setProperty("_acrylicBoundaryPending", true);
    QTimer::singleShot(0, window, [this, window]() {
        if (!window)
            return;
        window->setProperty("_acrylicBoundaryPending", false);

        HWND hwnd = acrylicHwnd(window);
        if (!hwnd)
            return;

        // 在 Qt 完成 setGeometry 之后再异步做原生外扩，避免 QWindowsWindow 判定
        // 请求几何与实际几何不一致而输出警告
        RECT rc{};
        if (!GetWindowRect(hwnd, &rc) || !acrylicExtendBoundaryRect(rc))
            return;
        SetWindowPos(hwnd, nullptr, rc.left, rc.top,
                     rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        if (window->property("_acrylicCustomMaximized").toBool()) {
            RECT actual{};
            if (GetWindowRect(hwnd, &actual)) {
                window->setProperty(
                    "_acrylicMaximizedNativeRect",
                    QRect(actual.left, actual.top,
                          actual.right - actual.left, actual.bottom - actual.top));
            }
        }
    });
}

void AcrylicBackend::scheduleMaximizedValidation(QWindow *window)
{
    if (!window || !window->property("_acrylicCustomMaximized").toBool())
        return;

    if (window->property("_acrylicValidatePending").toBool())
        return;

    window->setProperty("_acrylicValidatePending", true);
    QTimer::singleShot(0, window, [this, window]() {
        if (!window)
            return;
        window->setProperty("_acrylicValidatePending", false);
        validateCustomMaximized(window);
    });
}

void AcrylicBackend::validateCustomMaximized(QWindow *window)
{
    if (!window || !window->property("_acrylicCustomMaximized").toBool())
        return;

    const QRect expected = window->property("_acrylicMaximizedNativeRect").toRect();
    if (!expected.isValid())
        return;

    HWND hwnd = acrylicHwnd(window);
    if (!hwnd)
        return;

    RECT r{};
    if (!GetWindowRect(hwnd, &r))
        return;
    const QRect actual(r.left, r.top, r.right - r.left, r.bottom - r.top);
    if (actual == expected)
        return;

    // 系统贴靠、快捷键或其它外部操作改变了窗口几何，退出自定义最大化状态；
    // 否则会保留无圆角属性，在屏幕角落附近触发亚克力背景回退闪烁
    window->setProperty("_acrylicCustomMaximized", false);
    window->setProperty("_acrylicMaximizedNativeRect", QVariant());
    setRoundedCorners(window, true);
    emit windowMaximizedChanged(window, false);
}

void AcrylicBackend::setRoundedCorners(QWindow *window, bool rounded)
{
    if (!window || !mDwmSetWindowAttribute)
        return;

    HWND hwnd = acrylicHwnd(window);
    if (!hwnd)
        return;

    DWORD corner = rounded ? DWMWCP_ROUND : DWMWCP_DONOTROUND;
    HRESULT hr = mDwmSetWindowAttribute(
        hwnd,
        DWMWA_WINDOW_CORNER_PREFERENCE,
        &corner,
        sizeof(corner));

    if (!SUCCEEDED(hr))
        qWarning() << "Set background rounded corner Fail";
}

void AcrylicBackend::setMaximized(QWindow *window, bool maximized)
{
    if (!window)
        return;

    HWND hwnd = acrylicHwnd(window);
    if (!hwnd)
        return;

    if (maximized)
    {
        // 最大化：取消圆角（保持客户区边缘扩展，否则系统背景材质会消失）
        if (mDwmSetWindowAttribute)
        {
            DWORD corner = DWMWCP_DONOTROUND;
            mDwmSetWindowAttribute(
                hwnd,
                DWMWA_WINDOW_CORNER_PREFERENCE,
                &corner,
                sizeof(corner));
        }
    }
    else
    {
        // 还原：恢复圆角并重新应用材质
        setRoundedCorners(window, true);
        applyToWindow(window);
    }
}

void AcrylicBackend::enableFramelessResize(QWindow *window)
{
    if (!window)
        return;

    HWND hwnd = acrylicHwnd(window);
    if (!hwnd)
        return;

    if (!m_framelessResizeWindows.contains(window))
        m_framelessResizeWindows.append(window);
    registerNativeHandle(window, hwnd);

    // 窗口保持 Qt.Window 原生框架样式（DWM 系统材质要求），边框由 WM_NCCALCSIZE 裁掉；
    // 此处仅登记为可缩放窗口，由 WM_NCHITTEST 提供原生边缘缩放与 Aero Snap
}

bool AcrylicBackend::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
    Q_UNUSED(eventType)
    if (!message || !result)
        return false;

    MSG *msg = static_cast<MSG *>(message);
    const quintptr hwndKey = reinterpret_cast<quintptr>(msg->hwnd);
    if (!mAttachedHandles.contains(hwndKey))
        return false;

    switch (msg->message)
    {
    case WM_NCDESTROY:
        // 原生窗口销毁后移除句柄登记，避免句柄被复用时误用旧配置
        mAttachedHandles.removeAll(hwndKey);
        m_framelessResizeHandles.removeAll(hwndKey);
        return false;

    case WM_NCCALCSIZE:
        // 客户区始终铺满整个原生窗口：不调用 DefWindowProc，
        // 保留传入的窗口矩形作为客户区（Qt 会在消息返回后记录边距为 0）。
        // 这样在系统贴靠（特别是四分之一贴靠）改变系统边框度量时也不会残留原生边框/标题栏
        if (msg->wParam) {
            *result = 0;
            return true;
        }
        return false;

    // Qt Qt::Window 标准框架样式仅用于保持 DWM 系统背景材质，实际客户区由上方处理

    case WM_NCHITTEST:
    {
        // 固定尺寸窗口不允许系统边缘缩放，全部交给 QML 处理
        if (!m_framelessResizeHandles.contains(hwndKey))
        {
            *result = HTCLIENT;
            return true;
        }

        // 边缘区域交给系统进行原生缩放，其余区域交给 QML 处理
        LRESULT hit = HTCLIENT;
        if (!IsZoomed(msg->hwnd) && !IsIconic(msg->hwnd))
        {
            RECT windowRect;
            GetWindowRect(msg->hwnd, &windowRect);

            const int x = GET_X_LPARAM(msg->lParam) - windowRect.left;
            const int y = GET_Y_LPARAM(msg->lParam) - windowRect.top;
            const int width = windowRect.right - windowRect.left;
            const int height = windowRect.bottom - windowRect.top;
            const int border = 6;

            const bool left = x < border;
            const bool right = x >= width - border;
            const bool top = y < border;
            const bool bottom = y >= height - border;

            if (top && left)
                hit = HTTOPLEFT;
            else if (top && right)
                hit = HTTOPRIGHT;
            else if (bottom && left)
                hit = HTBOTTOMLEFT;
            else if (bottom && right)
                hit = HTBOTTOMRIGHT;
            else if (left)
                hit = HTLEFT;
            else if (right)
                hit = HTRIGHT;
            else if (top)
                hit = HTTOP;
            else if (bottom)
                hit = HTBOTTOM;
        }
        *result = hit;
        return true;
    }

    case WM_SHOWWINDOW:
        // 窗口显示时 Qt 可能重新为透明无边框窗口加上 WS_EX_LAYERED，
        // 该样式会让 DWM 忽略系统背景材质，这里再次移除
        if (msg->wParam)
        {
            LONG_PTR exStyle = GetWindowLongPtrW(msg->hwnd, GWL_EXSTYLE);
            if (exStyle & WS_EX_LAYERED)
                SetWindowLongPtrW(msg->hwnd, GWL_EXSTYLE, exStyle & ~WS_EX_LAYERED);
        }
        return false;

    default:
        break;
    }

    return false;
}

void AcrylicBackend::setEnabled(bool enabled)
{
    if (mEnabled == enabled)
        return;

    mEnabled = enabled;
    applyToAllWindows();
    emit enabledChanged(mEnabled);
}

void AcrylicBackend::setBackdropType(const QString &type)
{
    if (mBackdropType == type)
        return;

    const bool wasSystemBackdrop = !mBackdropType.isEmpty() && mBackdropType != "默认";
    mBackdropType = type;
    emit backdropTypeChanged(mBackdropType);

    if (mBackdropType == "默认" && wasSystemBackdrop) {
        // 切回默认时先保留旧材质 80ms，让 QML 先把不透明背景绘制出来再移除材质，
        // 否则材质先被移除而窗口仍为半透明，会闪一下全透明
        const quint64 generation = ++mApplyGeneration;
        mPendingDefaultApply = true;
        QTimer::singleShot(80, this, [this, generation]() {
            if (generation != mApplyGeneration)
                return;
            mPendingDefaultApply = false;
            applyToAllWindows();
        });
        return;
    }

    ++mApplyGeneration;
    mPendingDefaultApply = false;
    applyToAllWindows();
}

void AcrylicBackend::setDarkMode(bool dark)
{
    if (mDarkMode == dark)
        return;

    mDarkMode = dark;
    emit darkModeChanged(mDarkMode);
    // 切回默认的延迟期间不提前移除材质，由挂起的任务统一应用最新状态
    if (!mPendingDefaultApply)
        applyToAllWindows();
}

void AcrylicBackend::setOpacity(int opacity)
{
    int newOpacity = qBound(0, opacity, 100);
    if (mOpacity == newOpacity)
        return;

    mOpacity = newOpacity;
    // 透明度通过 QML 侧窗口背景 alpha 呈现，这里仅记录并通知
    emit opacityChanged(mOpacity);
}

void AcrylicBackend::setTintColor(const QColor &color)
{
    if (mTintColor == color)
        return;

    mTintColor = color;
    emit tintColorChanged(mTintColor);
}

void AcrylicBackend::applyToAllWindows()
{
    for (const auto &window : mWindows) {
        if (window)
            applyToWindow(window);
    }
}

void AcrylicBackend::applyToWindow(QWindow *window)
{
    if (!window || !mDwmSetWindowAttribute)
        return;

    // 隐藏且已销毁原生窗口的窗口（如已关闭的音频助手）不在这里重建原生窗口，
    // 保持关闭后资源已释放；等下次显示前由 prepareWindow() 统一创建并登记
    if (!window->handle() && !window->isVisible())
        return;

    HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
        return;
    registerNativeHandle(window, hwnd);

    // 系统背景材质渲染的前提：窗口不能以 WS_POPUP 创建（FramelessWindowHint），
    // 否则 DWM 会把材质降级为纯色；同时 Qt 为透明无边框窗口设置的 WS_EX_LAYERED
    // 也会让 DWM 忽略材质，这里一并移除
    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    LONG_PTR newExStyle = exStyle & ~WS_EX_LAYERED;
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    LONG_PTR newStyle = style & ~WS_POPUP;
    if (newExStyle != exStyle || newStyle != style) {
        if (newStyle != style)
            SetWindowLongPtrW(hwnd, GWL_STYLE, newStyle);
        if (newExStyle != exStyle)
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE, newExStyle);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE
                         | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }

    // 边框与阴影：底边留 1px 帧扩展以保留 DWM 系统阴影，并指定主题化边框颜色。
    // 贴住屏幕/工作区边界的边会向外扩 1px，DWM 的边框和阴影在这些边被屏幕/任务栏裁掉，
    // 只在没有贴边的可见边上呈现
    MARGINS margins = { 0, 0, 0, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);

    if (mDwmSetWindowAttribute) {
        const COLORREF borderColor = mDarkMode ? RGB(0x4A, 0x4D, 0x53) : RGB(0xE5, 0xE5, 0xEA);
        mDwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));
    }

    // 背景质感映射到 Windows 11 系统背景材质
    DWORD backdrop = DWMSBT_NONE;
    if (mBackdropType == "Mica")
        backdrop = DWMSBT_MAINWINDOW;
    else if (mBackdropType == "Mica Alt")
        backdrop = DWMSBT_TABBEDWINDOW;
    else if (mBackdropType == "亚克力")
        backdrop = DWMSBT_TRANSIENTWINDOW;

    // 参与主机背景渲染管线（仅 Mica 系列需要；亚克力使用桌面背景混合）
    BOOL hostBackdrop = (mBackdropType == "Mica" || mBackdropType == "Mica Alt") ? TRUE : FALSE;
    mDwmSetWindowAttribute(
        hwnd,
        DWMWA_USE_HOSTBACKDROPBRUSH,
        &hostBackdrop,
        sizeof(hostBackdrop));

    HRESULT hr = mDwmSetWindowAttribute(
        hwnd,
        DWMWA_SYSTEMBACKDROP_TYPE,
        &backdrop,
        sizeof(backdrop));

    // 系统材质跟随应用明暗模式（需在背景类型之后设置）
    BOOL dark = mDarkMode ? TRUE : FALSE;
    mDwmSetWindowAttribute(
        hwnd,
        DWMWA_USE_IMMERSIVE_DARK_MODE,
        &dark,
        sizeof(dark));

    // 贴边窗口把贴住工作区边界的边向外扩 1px，让 DWM 边框/阴影只留在未贴边的边上；
    // 切换背景质感时窗口可能已经贴边，没有新的位置消息，这里补做一次外扩
    {
        RECT rc{};
        if (GetWindowRect(hwnd, &rc) && acrylicExtendBoundaryRect(rc)) {
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            SetWindowPos(hwnd, nullptr, rc.left, rc.top, w, h,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            if (window->property("_acrylicCustomMaximized").toBool()) {
                RECT actual{};
                if (GetWindowRect(hwnd, &actual)) {
                    window->setProperty(
                        "_acrylicMaximizedNativeRect",
                        QRect(actual.left, actual.top,
                              actual.right - actual.left, actual.bottom - actual.top));
                }
            }
        }
    }

    if (!SUCCEEDED(hr))
        qWarning() << "Set background type" << mBackdropType.toUtf8().constData() << "Fail";
}
