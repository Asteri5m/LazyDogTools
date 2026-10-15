#ifndef SMOOTHSCROLLAREA_H
#define SMOOTHSCROLLAREA_H

/**
 * @file SmoothScrollArea.h
 * @brief 平滑滚动区域
 */
#include <QScrollArea>
#include <QTimer>
#include <QWheelEvent>
#include <QScrollBar>

class SmoothScrollArea : public QScrollArea
{
    Q_OBJECT

public:
    explicit SmoothScrollArea(QWidget *parent = nullptr);

    // 设置内容部件，并自动让其背景透明（Qt 6.12 起内容部件默认会填充灰底）
    void setWidget(QWidget *widget);

    // 开启/关闭 overlay 滚动条（悬浮、不占布局宽度，鼠标悬停显示、离开隐藏）
    void setOverlayScrollBar(bool enable);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private slots:
    void onSmoothScroll();

private:
    void syncOverlayScrollBar();

    QTimer *mScrollTimer;
    QTimer *mHideTimer;                      // 延迟隐藏定时器
    QScrollBar *mOverlayScrollBar = nullptr;
    bool mOverlayEnabled = false;

    double mVelocity = 0.0;
    double mCurrentOffset = 0.0;

    // 参数（核心）
    const double mFriction = 0.92;      // 摩擦力
    const double mMinVelocity = 0.9;    // 停止阈值
    const double mWheelStep = 1.15;     // 滚轮增益
};

#endif // SMOOTHSCROLLAREA_H
