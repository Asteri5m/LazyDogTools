/**
 * @file MacStyleSpinBox.cpp
 * @brief Mac样式的数值上下控件实现
 */

#include "MacStyleSpinBox.h"
#include "managers/ThemeManager.h"
#include "utils/Constants.h"

#include <QHBoxLayout>
#include <QIntValidator>
#include <QPainter>
#include <QPainterPath>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QEnterEvent>
#include <QEvent>
#include <QTimer>

namespace {
constexpr int kButtonAreaWidth = 18;  // 右侧上下按钮区域宽度
}

MacStyleSpinBox::MacStyleSpinBox(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(23);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_Hover);

    mEdit = new QLineEdit(this);
    mEdit->setFrame(false);
    mEdit->setAlignment(Qt::AlignRight);
    mEdit->setValidator(new QIntValidator(mMin, mMax, mEdit));
    mEdit->setStyleSheet(
        "QLineEdit { background: transparent; border: none; padding: 0; color: " COLOR_TEXT_PRIMARY "; }"
        "QLineEdit:disabled { color: " COLOR_TEXT_DISABLED "; }"
    );
    mEdit->setText(QString::number(mValue));
    mEdit->installEventFilter(this); // 监听输入框焦点变化，用于绘制边框反馈

    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 1, kButtonAreaWidth, 1); // 右侧留出上下按钮区域
    layout->setSpacing(0);
    layout->addWidget(mEdit);

    // 滚轮防抖提交：停止滚动一段时间后才提交最终值
    mCommitTimer = new QTimer(this);
    mCommitTimer->setSingleShot(true);
    mCommitTimer->setInterval(300);
    connect(mCommitTimer, &QTimer::timeout, this, &MacStyleSpinBox::commitValue);

    // 输入完成时校正数值并提交（值未变化则不会触发 valueChanged）
    connect(mEdit, &QLineEdit::editingFinished, this, [this]() {
        mCommitTimer->stop();  // 停止可能残留的滚轮防抖
        int v = mEdit->text().toInt();
        mValue = qBound(mMin, v, mMax);
        mEdit->setText(QString::number(mValue));
        commitValue();
        emit editingFinished();
    });

    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, &MacStyleSpinBox::onThemeChanged);
}

void MacStyleSpinBox::onThemeChanged()
{
    update();
}

void MacStyleSpinBox::setRange(int min, int max)
{
    mMin = min;
    mMax = max;
    mEdit->setValidator(new QIntValidator(mMin, mMax, mEdit));
    mValue = qBound(mMin, mValue, mMax);
    mCommittedValue = mValue;  // 外部设置视为已提交，不触发 valueChanged
    mEdit->setText(QString::number(mValue));
}

void MacStyleSpinBox::setValue(int value)
{
    mValue = qBound(mMin, value, mMax);
    mCommittedValue = mValue;  // 外部设置视为已提交，不触发 valueChanged
    mEdit->setText(QString::number(mValue));
}

int MacStyleSpinBox::value() const
{
    return mValue;
}

void MacStyleSpinBox::stepBy(int step)
{
    // 以输入框当前显示值为基准步进，避免忽略未提交的输入
    int base = mEdit->text().toInt();
    if (base < mMin || base > mMax) {
        base = mValue;
    }
    mValue = qBound(mMin, base + step, mMax);
    mEdit->setText(QString::number(mValue));
    // 不在此处提交，由调用方决定提交时机（点击立即提交、滚轮防抖提交）
}

void MacStyleSpinBox::commitValue()
{
    // 仅当值相对上次提交真正变化时才发出 valueChanged，避免无意义的持久化
    if (mValue != mCommittedValue) {
        mCommittedValue = mValue;
        emit valueChanged(mValue);
    }
}

void MacStyleSpinBox::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

    drawBackgroundAndBorder(p);
    drawArrows(p);
}

void MacStyleSpinBox::drawBackgroundAndBorder(QPainter &p)
{
    QRectF rect = this->rect();
    rect.adjust(1, 1, -1, -1);

    QPainterPath path;
    path.addRoundedRect(rect, RADIUS_SMALL, RADIUS_SMALL);

    // 背景：禁用时使用明显更深的灰色
    p.fillPath(path, isEnabled() ? QColor(COLOR_WHITE) : QColor("#F0F0F0"));

    // 边框：禁用时淡灰，焦点时加粗主色，悬停时主色，默认灰色
    QPen pen;
    pen.setWidth(1);
    if (!isEnabled()) {
        pen.setColor(QColor("#D9D9D9"));
    } else if (mHasFocus) {
        pen.setColor(ThemeManager::instance().primaryColor());
        pen.setWidth(2);
    } else if (mIsHovered) {
        pen.setColor(ThemeManager::instance().primaryColor());
    } else {
        pen.setColor(QColor(COLOR_BORDER_DARK));
    }
    p.setPen(pen);
    p.drawPath(path);
}

void MacStyleSpinBox::drawArrows(QPainter &p)
{
    const qreal splitY = height() / 2.0;        // 分割线位置（浮点，保证上下对称）
    const qreal topInner = 2.0;                 // 上边框内沿
    const qreal bottomInner = height() - 2.0;   // 下边框内沿
    const qreal buttonLeft = width() - kButtonAreaWidth;
    const qreal centerX = buttonLeft + kButtonAreaWidth / 2.0;

    // 按下时对应按钮区域高亮，裁剪到控件圆角内以贴合圆角
    if (mUpPressed || mDownPressed) {
        QPainterPath clipPath;
        clipPath.addRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), RADIUS_SMALL, RADIUS_SMALL);
        p.save();
        p.setClipPath(clipPath);
        if (mUpPressed) {
            p.fillRect(QRectF(buttonLeft, topInner, kButtonAreaWidth, splitY - topInner),
                       ThemeManager::instance().primaryHoverColor());
        }
        if (mDownPressed) {
            p.fillRect(QRectF(buttonLeft, splitY, kButtonAreaWidth, bottomInner - splitY),
                       ThemeManager::instance().primaryHoverColor());
        }
        p.restore();
    }

    // 按钮区分割线
    p.setPen(QColor(COLOR_BORDER_LIGHT));
    p.drawLine(QPointF(buttonLeft, topInner), QPointF(buttonLeft, bottomInner));   // 垂直分割线
    p.drawLine(QPointF(buttonLeft, splitY), QPointF(width() - 2.0, splitY));       // 水平分割线

    // 箭头颜色：默认灰色，按下时用主题主色，禁用浅灰
    QColor normalColor = isEnabled() ? QColor(COLOR_TEXT_SECONDARY) : QColor(COLOR_TEXT_DISABLED);
    QColor upColor = mUpPressed ? ThemeManager::instance().primaryColor() : normalColor;
    QColor downColor = mDownPressed ? ThemeManager::instance().primaryColor() : normalColor;

    // 箭头尺寸：半宽 3、半高 1.75（张角约 120°），在各自半区内居中，
    // 到分割线与到边框的间距完全一致
    const qreal halfW = 3.0;
    const qreal halfH = 1.75;

    // 上箭头（V形朝上），在上半区居中
    qreal upCenterY = (topInner + splitY) / 2.0;
    QPainterPath upPath;
    upPath.moveTo(centerX - halfW, upCenterY + halfH);
    upPath.lineTo(centerX, upCenterY - halfH);
    upPath.lineTo(centerX + halfW, upCenterY + halfH);

    QPen upPen(upColor);
    upPen.setWidthF(1.5);
    upPen.setCapStyle(Qt::RoundCap);
    upPen.setJoinStyle(Qt::RoundJoin);
    p.setPen(upPen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(upPath);

    // 下箭头（V形朝下），在下半区居中
    qreal downCenterY = (splitY + bottomInner) / 2.0;
    QPainterPath downPath;
    downPath.moveTo(centerX - halfW, downCenterY - halfH);
    downPath.lineTo(centerX, downCenterY + halfH);
    downPath.lineTo(centerX + halfW, downCenterY - halfH);

    QPen downPen(downColor);
    downPen.setWidthF(1.5);
    downPen.setCapStyle(Qt::RoundCap);
    downPen.setJoinStyle(Qt::RoundJoin);
    p.setPen(downPen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(downPath);
}

void MacStyleSpinBox::mousePressEvent(QMouseEvent *event)
{
    if (!isEnabled()) {
        QWidget::mousePressEvent(event);
        return;
    }

    if (event->button() == Qt::LeftButton) {
        QPointF pos = event->position();
        // 与绘制一致：以浮点分割线划分上下点击区域
        if (pos.x() >= width() - kButtonAreaWidth) {
            if (pos.y() < height() / 2.0) {
                mUpPressed = true;
                stepBy(1);
            } else {
                mDownPressed = true;
                stepBy(-1);
            }
            commitValue();  // 点击上下按钮立即提交
            update();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void MacStyleSpinBox::mouseReleaseEvent(QMouseEvent *event)
{
    if (mUpPressed || mDownPressed) {
        mUpPressed = false;
        mDownPressed = false;
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void MacStyleSpinBox::wheelEvent(QWheelEvent *event)
{
    if (!isEnabled()) {
        QWidget::wheelEvent(event);
        return;
    }
    stepBy(event->angleDelta().y() > 0 ? 1 : -1);
    mCommitTimer->start();  // 重置防抖定时器，停止滚动后才提交最终值
    event->accept();
}

void MacStyleSpinBox::enterEvent(QEnterEvent *event)
{
    Q_UNUSED(event);
    mIsHovered = true;
    update();
}

void MacStyleSpinBox::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    mIsHovered = false;
    update();
}

bool MacStyleSpinBox::eventFilter(QObject *obj, QEvent *event)
{
    if (obj == mEdit) {
        if (event->type() == QEvent::FocusIn) {
            mHasFocus = true;
            update();
        } else if (event->type() == QEvent::FocusOut) {
            mHasFocus = false;
            update();
        }
    }
    return QWidget::eventFilter(obj, event);
}
