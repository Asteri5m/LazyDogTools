#ifndef ACRYLICBACKEND_H
#define ACRYLICBACKEND_H

/**
 * @file platform/AcrylicBackend.h
 * @author Asteri5m
 * @date 2026-12-18
 * @brief 亚克力效果后端 - 将 DWM 毛玻璃封装为 QML 可用的单例辅助类
 *
 * 通过 DWM (Desktop Window Manager) 的 SetWindowAttribute 接口为窗口设置
 * 系统级亚克力背景。与 QML 的 QQuickWindow 配合：窗口需要设置透明标志，
 * 由本类在窗口显示后调用 DWM 扩展客户区并设置系统背景类型。
 */

#include <QObject>
#include <QAbstractNativeEventFilter>
#include <QQuickWindow>
#include <QColor>
#include <QWindow>
#include <QRect>
#include <QList>
#include <QPointer>

#include <windows.h>

class AcrylicBackend : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(int opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(QColor tintColor READ tintColor WRITE setTintColor NOTIFY tintColorChanged)
    // 背景质感：默认 / Mica / Mica Alt / 亚克力
    Q_PROPERTY(QString backdropType READ backdropType WRITE setBackdropType NOTIFY backdropTypeChanged)
    // 深色模式（用于让系统背景材质匹配窗口明暗主题）
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)

public:
    explicit AcrylicBackend(QObject *parent = nullptr);
    ~AcrylicBackend() override = default;

    static AcrylicBackend &instance();

    // 将 QML 窗口注册到亚克力后端（窗口创建完成后调用）
    Q_INVOKABLE void attach(QWindow *window);

    // 重新显示已销毁的原生窗口前，先按隐藏窗口方式创建原生窗口并应用材质配置，
    // 避免直接显示时 Qt 计算出的边框边距与客户区不一致
    Q_INVOKABLE void prepareWindow(QWindow *window);

    // 亚克力在系统打开动画期间没有模糊效果，会透出背景；显示窗口前调用，等首帧画好后再一次性显示
    Q_INVOKABLE void revealWhenReady(QWindow *window);

    // 设置窗口圆角与柔化阴影（Windows 11 通过 DWM 圆角 + 系统阴影实现）
    Q_INVOKABLE void setRoundedCorners(QWindow *window, bool rounded);

    // 设置窗口最大化状态（最大化时取消圆角和边缘扩展）
    Q_INVOKABLE void setMaximized(QWindow *window, bool maximized);

    // 切换窗口自定义最大化状态（铺满当前屏幕工作区），返回切换后的状态
    Q_INVOKABLE bool toggleMaximized(QWindow *window);

    // 自定义最大化状态下拖动标题栏：按光标位置还原窗口并返回还原后的状态
    Q_INVOKABLE bool restoreMaximizedForDrag(QWindow *window, qreal localX, qreal localY);

    // 为无边框窗口启用原生边缘缩放与 Windows 拖拽贴靠行为
    Q_INVOKABLE void enableFramelessResize(QWindow *window);

    // 获取窗口所在屏幕的可用工作区（全局逻辑坐标）
    Q_INVOKABLE QRect windowAvailableGeometry(QWindow *window) const;

    // 获取指定位置所在屏幕的可用工作区，不在任何屏幕上时返回主屏
    Q_INVOKABLE QRect availableGeometryAt(const QRect &geometry) const;

    // 窗口标题栏是否位于某个屏幕内（恢复窗口位置前检查）
    Q_INVOKABLE bool isOnScreen(const QRect &geometry) const;

    // 窗口的常规几何（自定义最大化时返回还原后的几何）
    Q_INVOKABLE QRect normalGeometry(QWindow *window) const;

    // 将已释放但仍被堆占用的内存归还系统（窗口全部关闭后调用）
    Q_INVOKABLE void trimMemory() const;

    // 启用状态
    bool enabled() const { return mEnabled; }
    void setEnabled(bool enabled);

    // 透明度 (0-100)
    int opacity() const { return mOpacity; }
    void setOpacity(int opacity);

    // 着色颜色
    QColor tintColor() const { return mTintColor; }
    void setTintColor(const QColor &color);

    // 背景质感
    QString backdropType() const { return mBackdropType; }
    void setBackdropType(const QString &type);

    // 明暗模式
    bool darkMode() const { return mDarkMode; }
    void setDarkMode(bool dark);

    // 是否支持系统级亚克力
    Q_INVOKABLE bool isSupported() const { return mDwmSetWindowAttribute != nullptr; }

signals:
    void enabledChanged(bool enabled);
    void opacityChanged(int opacity);
    void tintColorChanged(const QColor &color);
    void backdropTypeChanged(const QString &type);
    void darkModeChanged(bool dark);
    // 系统贴靠等外部操作结束自定义最大化状态（用于同步 QML 的最大化状态）
    void windowMaximizedChanged(QWindow *window, bool maximized);

protected:
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    void registerNativeHandle(QWindow *window, HWND hwnd);
    void setupNativeWindow(QWindow *window);
    void syncContentSize(QWindow *window, const QSize &targetSize);
    void scheduleContentSizeSync(QWindow *window, const QSize &targetSize);
    void applyToWindow(QWindow *window);
    void applyToAllWindows();
    void applyCustomMaximizedGeometry(QWindow *window);
    void scheduleBoundaryExpansion(QWindow *window);
    void scheduleMaximizedValidation(QWindow *window);
    void validateCustomMaximized(QWindow *window);

private:
    bool   mEnabled = false;
    int    mOpacity = 25;                              // 透明度 (0-100)
    QColor mTintColor = QColor(255, 255, 255, 255);    // 着色颜色
    QList<QPointer<QWindow>> mWindows;                 // 已注册窗口
    QString mBackdropType = "默认";
    bool mDarkMode = false;
    QList<quintptr> mAttachedHandles;                   // 所有已注册窗口句柄
    QList<quintptr> m_framelessResizeHandles;          // 启用原生缩放的无边框窗口句柄
    QList<QPointer<QWindow>> m_framelessResizeWindows; // 需要原生边缘缩放技能的窗口（跨原生窗口重建保留）
    bool m_nativeFilterInstalled = false;
    quint64 mApplyGeneration = 0;                      // 延迟应用代次（用于取消过期任务）
    bool mPendingDefaultApply = false;                 // 切回“默认”时等待 QML 先绘制不透明背景

    using DwmSetWindowAttributeFunc = HRESULT(WINAPI*)(HWND hwnd, DWORD dwAttribute, LPCVOID pvAttribute, DWORD cbAttribute);
    DwmSetWindowAttributeFunc mDwmSetWindowAttribute = nullptr;
};

#endif // ACRYLICBACKEND_H
