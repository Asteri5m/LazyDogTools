#ifndef SEPARATORLINE_H
#define SEPARATORLINE_H

/**
 * @file SeparatorLine.h
 * @brief 自绘水平分割线，使用 cosmetic pen 保证线宽恒为 1 物理像素，
 *        避免高 DPI 缩放下 setFixedHeight(1) 产生的亚像素抖动
 */

#include <QWidget>

class SeparatorLine : public QWidget
{
    Q_OBJECT

public:
    explicit SeparatorLine(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

#endif // SEPARATORLINE_H
