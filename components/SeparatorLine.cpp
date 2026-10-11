/**
 * @file SeparatorLine.cpp
 * @brief 自绘水平分割线实现
 */

#include "SeparatorLine.h"
#include "utils/Constants.h"

#include <QPainter>

SeparatorLine::SeparatorLine(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(1);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void SeparatorLine::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);

    // cosmetic pen：线宽为 1 设备像素，不受 DPI 缩放影响，避免亚像素抖动
    QPen pen(QColor(COLOR_SEPARATOR));
    pen.setWidth(1);
    pen.setCosmetic(true);
    painter.setPen(pen);
    painter.drawLine(QPointF(0, 0.5), QPointF(width(), 0.5));
}
