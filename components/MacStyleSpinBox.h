#ifndef MACSTYLESPINBOX_H
#define MACSTYLESPINBOX_H

/**
 * @file MacStyleSpinBox.h
 * @brief Mac样式的数值上下控件
 */

#include <QWidget>
#include <QLineEdit>

class ThemeManager;
class QTimer;

class MacStyleSpinBox : public QWidget
{
    Q_OBJECT

public:
    explicit MacStyleSpinBox(QWidget *parent = nullptr);

    // 设置数值范围
    void setRange(int min, int max);
    // 设置当前值
    void setValue(int value);
    // 获取当前值
    int value() const;

public slots:
    void onThemeChanged();

signals:
    // 数值变化（步进或输入提交时触发）
    void valueChanged(int value);
    // 输入完成（失焦或回车）
    void editingFinished();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void stepBy(int step);
    void commitValue();  // 值真正变化时提交（emit valueChanged）
    void drawBackgroundAndBorder(QPainter &painter);
    void drawArrows(QPainter &painter);

    QLineEdit *mEdit;
    int mMin { 1 };
    int mMax { 100 };
    int mValue { 1 };
    int mCommittedValue { 1 };  // 已提交（已持久化）的值，用于判断是否真正变化
    QTimer *mCommitTimer;       // 滚轮防抖定时器，停止滚动后才提交
    bool mIsHovered { false };
    bool mHasFocus { false };
    bool mUpPressed { false };
    bool mDownPressed { false };
};

#endif // MACSTYLESPINBOX_H
