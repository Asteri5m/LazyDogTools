/**
 * @file SmoothScrollArea.cpp
 * @brief 平滑滚动区域
 */

#include "SmoothScrollArea.h"
#include <QPalette>
#include <QResizeEvent>

namespace {

// 滚动条统一样式（透明底 + 圆角滑块）
QString scrollBarStyleString()
{
    return R"(
            QScrollBar:vertical {
                background: transparent;
                width: 12px;
                margin: 2px;
            }
            QScrollBar::handle:vertical {
                background: rgba(120, 120, 120, 160);
                border-radius: 4px;
                min-height: 30px;
            }
            QScrollBar::handle:vertical:hover {
                background: rgba(120, 120, 120, 220);
            }
            QScrollBar::handle:vertical:pressed {
                background: rgba(120, 120, 120, 255);
            }
            QScrollBar::sub-line:vertical,
            QScrollBar::add-line:vertical {
                height: 0px;
                background: none;
            }
            QScrollBar::add-page:vertical,
            QScrollBar::sub-page:vertical {
                background: transparent;
            }
            QScrollBar:horizontal {
                background: transparent;
                height: 12px;
                margin: 2px;
            }
            QScrollBar::handle:horizontal {
                background: rgba(120, 120, 120, 160);
                border-radius: 4px;
                min-width: 30px;
            }
            QScrollBar::handle:horizontal:hover {
                background: rgba(120, 120, 120, 220);
            }
            QScrollBar::handle:horizontal:pressed {
                background: rgba(120, 120, 120, 255);
            }
            QScrollBar::sub-line:horizontal,
            QScrollBar::add-line:horizontal {
                width: 0px;
                background: none;
            }
            QScrollBar::add-page:horizontal,
            QScrollBar::sub-page:horizontal {
                background: transparent;
            }
            )";
}

} // namespace

SmoothScrollArea::SmoothScrollArea(QWidget *parent)
    : QScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);

    // 透明背景（Qt 6.12 起 viewport 默认会填充灰色背景，需显式关闭自动填充）
    setAttribute(Qt::WA_TranslucentBackground);
    setAutoFillBackground(false);
    viewport()->setAttribute(Qt::WA_TranslucentBackground);
    viewport()->setAutoFillBackground(false);
    viewport()->setBackgroundRole(QPalette::NoRole);

    setWidgetResizable(true);

    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    // 平滑滚动 Timer
    mScrollTimer = new QTimer(this);
    connect(mScrollTimer, &QTimer::timeout, this, &SmoothScrollArea::onSmoothScroll);
    mScrollTimer->setInterval(16); // 60 FPS

    horizontalScrollBar()->setStyleSheet(scrollBarStyleString());
    verticalScrollBar()->setStyleSheet(scrollBarStyleString());

    // 默认滚动条 -> overlay 的同步连接（常驻，由 mOverlayEnabled 控制是否生效）
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, &SmoothScrollArea::syncOverlayScrollBar);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &SmoothScrollArea::syncOverlayScrollBar);

    // 延迟隐藏定时器
    mHideTimer = new QTimer(this);
    mHideTimer->setSingleShot(true);
    mHideTimer->setInterval(100);
    connect(mHideTimer, &QTimer::timeout, this, [this]() {
        // 鼠标既不在 viewport 也不在 overlay 上时才隐藏
        if (mOverlayScrollBar
            && !viewport()->underMouse()
            && !mOverlayScrollBar->underMouse()) {
            mOverlayScrollBar->hide();
        }
    });

    viewport()->setMouseTracking(true);
    viewport()->installEventFilter(this);
}

void SmoothScrollArea::setWidget(QWidget *widget)
{
    QScrollArea::setWidget(widget);
    if (widget) {
        // 内容部件默认会继承 viewport 的调色板背景，需显式关闭填充
        widget->setAttribute(Qt::WA_TranslucentBackground);
        widget->setAutoFillBackground(false);
    }
}

void SmoothScrollArea::setOverlayScrollBar(bool enable)
{
    mOverlayEnabled = enable;

    if (enable) {
        // 隐藏默认滚动条，viewport 占满、内容不被挤压
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

        if (!mOverlayScrollBar) {
            mOverlayScrollBar = new QScrollBar(Qt::Vertical, this);
            mOverlayScrollBar->setStyleSheet(scrollBarStyleString());
            mOverlayScrollBar->setMouseTracking(true);
            mOverlayScrollBar->installEventFilter(this);
            mOverlayScrollBar->hide();

            // overlay -> 默认滚动条（用户拖动 overlay 时）
            connect(mOverlayScrollBar, &QScrollBar::valueChanged,
                    verticalScrollBar(), &QScrollBar::setValue);
        }

        syncOverlayScrollBar();
    } else {
        // 恢复默认滚动条
        setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

        if (mOverlayScrollBar) {
            mHideTimer->stop();
            mOverlayScrollBar->hide();
        }
    }
}

void SmoothScrollArea::syncOverlayScrollBar()
{
    if (!mOverlayEnabled || !mOverlayScrollBar) {
        return;
    }

    QScrollBar *vbar = verticalScrollBar();

    mOverlayScrollBar->blockSignals(true);
    mOverlayScrollBar->setRange(vbar->minimum(), vbar->maximum());
    mOverlayScrollBar->setPageStep(vbar->pageStep());
    mOverlayScrollBar->setValue(vbar->value());
    mOverlayScrollBar->blockSignals(false);

    // 无可滚动内容时，无论是否 hover 都隐藏
    if (vbar->maximum() == vbar->minimum()) {
        mHideTimer->stop();
        mOverlayScrollBar->hide();
    }
}

void SmoothScrollArea::resizeEvent(QResizeEvent *event)
{
    QScrollArea::resizeEvent(event);

    if (mOverlayScrollBar) {
        // overlay 滚动条悬浮定位到右侧（宽度与 QSS 一致，贴边显示）
        const int barWidth = 12;
        mOverlayScrollBar->setGeometry(width() - barWidth, 0, barWidth, height());
        mOverlayScrollBar->raise();
    }

    // 尺寸变化后同步 range/pageStep（pageStep 不触发 rangeChanged，需在此手动同步）
    syncOverlayScrollBar();
}

bool SmoothScrollArea::eventFilter(QObject *obj, QEvent *event)
{
    if (!mOverlayEnabled || !mOverlayScrollBar) {
        return QScrollArea::eventFilter(obj, event);
    }

    if (obj == viewport()) {
        if (event->type() == QEvent::Enter) {
            mHideTimer->stop();
            if (verticalScrollBar()->maximum() > verticalScrollBar()->minimum()) {
                mOverlayScrollBar->show();
            }
        } else if (event->type() == QEvent::Leave) {
            mHideTimer->start();
        }
    } else if (obj == mOverlayScrollBar) {
        if (event->type() == QEvent::Enter) {
            mHideTimer->stop();
        } else if (event->type() == QEvent::Leave) {
            mHideTimer->start();
        }
    }

    return QScrollArea::eventFilter(obj, event);
}

void SmoothScrollArea::wheelEvent(QWheelEvent *event)
{
    // 获取滚轮增量
    const double delta = event->angleDelta().y();

    // 累积速度（关键）
    mVelocity += (-delta / 120.0) * 8.0 * mWheelStep;

    // 限制最大速度（防止飞出去）
    mVelocity = qBound(-120.0, mVelocity, 120.0);

    // 启动惯性
    if (!mScrollTimer->isActive())
    {
        mScrollTimer->start();
    }

    // 滚动时显示 overlay 滚动条，滚动结束后延迟隐藏
    if (mOverlayEnabled && mOverlayScrollBar
        && verticalScrollBar()->maximum() > verticalScrollBar()->minimum()) {
        mOverlayScrollBar->show();
        mHideTimer->start();
    }

    event->accept();
}

void SmoothScrollArea::onSmoothScroll()
{
    // 速度衰减
    mVelocity *= mFriction;

    // 停止条件
    if (qAbs(mVelocity) < mMinVelocity)
    {
        mVelocity = 0;
        mScrollTimer->stop();
        return;
    }

    // 当前滚动位置
    QScrollBar *bar = verticalScrollBar();

    mCurrentOffset = bar->value();

    // 更新位置
    mCurrentOffset += mVelocity;

    // 像素对齐（防止 1px 抖动）
    int finalValue = qRound(mCurrentOffset);

    bar->setValue(finalValue);
}
