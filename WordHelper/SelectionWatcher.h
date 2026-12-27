#ifndef SELECTIONWATCHER_H
#define SELECTIONWATCHER_H

/**
 * @file SelectionWatcher.h
 * @brief 划词检测：发现用户在其他程序里选中了文字，并在需要时读取选中的内容
 *
 * 只轮询鼠标左键状态，不安装全局钩子，不影响游戏中的鼠标响应。
 * 检测阶段不读取任何文字，调用 fetchText() 后才读取。
 */

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QThreadPool>
#include <QTimer>
#include <qt_windows.h>

class QMimeData;

class SelectionWatcher : public QObject
{
    Q_OBJECT
public:
    explicit SelectionWatcher(QObject *parent = nullptr);
    ~SelectionWatcher() override;

    void setEnabled(bool enabled);
    // 读取当前选中的文字，完成后发出 textReady；读取失败时内容为空
    void fetchText();
    // 放弃尚未发出复制按键的读取；已发出时仍会等复制完成并恢复剪贴板
    void cancelFetch();

signals:
    // 可能选中了文字，pos 为松开鼠标的位置
    void selected(const QPoint &pos);
    // 在其他程序的窗口上按下了鼠标
    void pressedOutside();
    void textReady(const QString &text);

private:
    QTimer mPollTimer;
    QTimer mCopyTimer;
    QThreadPool mPool;

    // 鼠标状态
    bool mDown = false;
    bool mPressOwn = false;
    bool mPressTextCursor = false;
    bool mDoubleClick = false;
    QPoint mPressPos;
    QPoint mLastClickPos;
    QElapsedTimer mClickTimer;
    HWND mTarget = nullptr;

    // 复制过程
    bool mFetching = false;
    bool mCopySent = false;
    int mCopyTicks = 0;
    DWORD mSequence = 0;
    QMimeData *mBackup = nullptr;

    void poll();
    // own 表示鼠标位于本程序窗口上，textCursor 表示当前为文本光标
    void sample(bool down, const QPoint &pos, bool own, bool textCursor);
    void onCopyTick();
    // 备份剪贴板；原有内容无法备份时返回 false
    bool backupClipboard();
    void restoreClipboard();
    void readByAutomation();
    void finish(const QString &text);
};

#endif // SELECTIONWATCHER_H
