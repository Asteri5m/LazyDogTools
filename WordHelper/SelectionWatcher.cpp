/**
 * @file SelectionWatcher.cpp
 * @brief 划词检测实现
 */

#include "SelectionWatcher.h"
#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QMimeData>
#include <shellapi.h>
#include <uiautomation.h>

namespace {

constexpr int kPollMs = 25;
constexpr int kDragDistance = 8;
constexpr int kClickDistance = 6;
// 等目标程序完成选中后再显示按钮
constexpr int kSettleMs = 150;
constexpr int kCopyTickMs = 20;
constexpr int kCopyMaxTicks = 40;
constexpr int kMaxTextLength = 5000;

QString windowClass(HWND window)
{
    wchar_t name[128] = {};
    GetClassNameW(window, name, 128);
    return QString::fromWCharArray(name);
}

bool isOwnWindow(HWND window)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

// 终端里 Ctrl+C 可能中断正在运行的命令，不能用模拟复制的方式读取
bool isTerminal(HWND window)
{
    static const QStringList classes = {
        QStringLiteral("ConsoleWindowClass"), QStringLiteral("CASCADIA_HOSTING_WINDOW_CLASS"),
        QStringLiteral("PseudoConsoleWindow"), QStringLiteral("mintty"),
        QStringLiteral("PuTTY"), QStringLiteral("VirtualConsoleClass")
    };
    return classes.contains(windowClass(window));
}

// 这些程序使用自绘光标，无法靠系统文本光标判断
bool usesCustomTextCursor(HWND window)
{
    static const QStringList classes = {
        QStringLiteral("OpusApp"), QStringLiteral("AcrobatSDIWindow")
    };
    return classes.contains(windowClass(window)) || isTerminal(window);
}

bool isTextCursor()
{
    CURSORINFO info {};
    info.cbSize = sizeof(info);
    return GetCursorInfo(&info) && info.hCursor == LoadCursorW(nullptr, IDC_IBEAM);
}

bool modifierHeld()
{
    for (int key : { VK_CONTROL, VK_SHIFT, VK_MENU, VK_LWIN, VK_RWIN }) {
        if (GetAsyncKeyState(key) & 0x8000)
            return true;
    }
    return false;
}

void sendCopy()
{
    INPUT inputs[4] = {};
    const WORD keys[4] = { VK_CONTROL, 'C', 'C', VK_CONTROL };
    for (int i = 0; i < 4; ++i) {
        inputs[i].type = INPUT_KEYBOARD;
        inputs[i].ki.wVk = keys[i];
        inputs[i].ki.wScan = static_cast<WORD>(MapVirtualKeyW(keys[i], MAPVK_VK_TO_VSC));
        inputs[i].ki.dwFlags = i >= 2 ? KEYEVENTF_KEYUP : 0;
    }
    SendInput(4, inputs, sizeof(INPUT));
}

template <typename T>
void release(T *&object)
{
    if (object)
        object->Release();
    object = nullptr;
}

QString selectionOf(IUIAutomationElement *element)
{
    IUIAutomationTextPattern *pattern = nullptr;
    if (FAILED(element->GetCurrentPatternAs(UIA_TextPatternId, IID_PPV_ARGS(&pattern))) || !pattern)
        return {};
    QString text;
    IUIAutomationTextRangeArray *ranges = nullptr;
    if (SUCCEEDED(pattern->GetSelection(&ranges)) && ranges) {
        int count = 0;
        ranges->get_Length(&count);
        for (int i = 0; i < count && text.size() < kMaxTextLength; ++i) {
            IUIAutomationTextRange *range = nullptr;
            if (FAILED(ranges->GetElement(i, &range)) || !range)
                continue;
            BSTR content = nullptr;
            if (SUCCEEDED(range->GetText(kMaxTextLength, &content)) && content) {
                text += QString::fromWCharArray(content, static_cast<int>(SysStringLen(content)));
                SysFreeString(content);
            }
            release(range);
        }
    }
    release(ranges);
    release(pattern);
    return text;
}

// 通过系统辅助功能接口读取焦点控件中选中的文字；在工作线程中调用
QString automationSelection()
{
    const bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    QString text;
    IUIAutomation2 *automation = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&automation))) && automation) {
        // 目标程序无响应时尽快放弃
        automation->put_ConnectionTimeout(1000);
        automation->put_TransactionTimeout(1000);
        IUIAutomationElement *element = nullptr;
        IUIAutomationTreeWalker *walker = nullptr;
        automation->GetFocusedElement(&element);
        automation->get_ControlViewWalker(&walker);
        BOOL password = FALSE;
        if (element)
            element->get_CurrentIsPassword(&password);
        for (int depth = 0; element && !password && depth < 5; ++depth) {
            text = selectionOf(element);
            if (!text.isEmpty() || !walker)
                break;
            IUIAutomationElement *parent = nullptr;
            walker->GetParentElement(element, &parent);
            release(element);
            element = parent;
        }
        release(element);
        release(walker);
    }
    release(automation);
    if (initialized)
        CoUninitialize();
    return text;
}

} // namespace

SelectionWatcher::SelectionWatcher(QObject *parent)
    : QObject(parent)
{
    mPool.setMaxThreadCount(1);
    mPollTimer.setInterval(kPollMs);
    connect(&mPollTimer, &QTimer::timeout, this, &SelectionWatcher::poll);
    mCopyTimer.setInterval(kCopyTickMs);
    connect(&mCopyTimer, &QTimer::timeout, this, &SelectionWatcher::onCopyTick);
}

SelectionWatcher::~SelectionWatcher()
{
    if (mBackup)
        restoreClipboard();
    mPool.waitForDone();
}

void SelectionWatcher::setEnabled(bool enabled)
{
    if (enabled == mPollTimer.isActive())
        return;
    mDown = false;
    mPressOwn = true;   // 忽略启用瞬间已经按下的鼠标
    if (enabled) {
        mPollTimer.start();
    } else {
        mPollTimer.stop();
        cancelFetch();
    }
}

void SelectionWatcher::poll()
{
    const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    const bool down = (GetAsyncKeyState(button) & 0x8000) != 0;
    if (down == mDown)
        return;
    POINT native {};
    GetCursorPos(&native);
    sample(down, QCursor::pos(), isOwnWindow(WindowFromPoint(native)), isTextCursor());
}

void SelectionWatcher::sample(bool down, const QPoint &pos, bool own, bool textCursor)
{
    mDown = down;
    if (down) {
        mPressOwn = own;
        if (own)
            return;
        emit pressedOutside();
        mPressPos = pos;
        mPressTextCursor = textCursor;
        mDoubleClick = mClickTimer.isValid()
                && mClickTimer.elapsed() <= static_cast<qint64>(GetDoubleClickTime()) + kPollMs
                && (pos - mLastClickPos).manhattanLength() <= kClickDistance;
        return;
    }
    if (mPressOwn)
        return;

    const bool dragged = (pos - mPressPos).manhattanLength() >= kDragDistance;
    if (dragged) {
        mClickTimer.invalidate();
    } else {
        mClickTimer.start();
        mLastClickPos = pos;
    }
    if (!dragged && !mDoubleClick)
        return;

    const HWND target = GetForegroundWindow();
    if (!target || isOwnWindow(target)
            || !(mPressTextCursor || textCursor || usesCustomTextCursor(target)))
        return;
    QTimer::singleShot(kSettleMs, this, [this, target, pos]() {
        QUERY_USER_NOTIFICATION_STATE state;
        const bool game = SUCCEEDED(SHQueryUserNotificationState(&state))
                && state == QUNS_RUNNING_D3D_FULL_SCREEN;
        if (!mPollTimer.isActive() || mDown || mFetching || game || GetForegroundWindow() != target)
            return;
        mTarget = target;
        emit selected(pos);
    });
}

void SelectionWatcher::fetchText()
{
    if (mFetching)
        return;
    mFetching = true;
    // 焦点已切到别的窗口时不读取，避免把按键发给错误的程序
    if (!mTarget || GetForegroundWindow() != mTarget) {
        finish(QString());
        return;
    }
    if (isTerminal(mTarget)) {
        readByAutomation();
        return;
    }
    mCopySent = false;
    mCopyTicks = 0;
    mCopyTimer.start();
}

void SelectionWatcher::cancelFetch()
{
    if (!mCopyTimer.isActive() || mCopySent)
        return;
    mCopyTimer.stop();
    mFetching = false;
}

void SelectionWatcher::onCopyTick()
{
    ++mCopyTicks;
    if (!mCopySent) {
        if (GetForegroundWindow() != mTarget || mCopyTicks > kCopyMaxTicks) {
            mCopyTimer.stop();
            finish(QString());
            return;
        }
        if (modifierHeld())
            return;
        // 先备份剪贴板，读取后恢复原内容；无法备份时不使用复制，避免丢失用户的内容
        if (!backupClipboard()) {
            mCopyTimer.stop();
            readByAutomation();
            return;
        }
        mSequence = GetClipboardSequenceNumber();
        sendCopy();
        mCopySent = true;
        mCopyTicks = 0;
        return;
    }

    if (GetClipboardSequenceNumber() != mSequence) {
        const QString text = QGuiApplication::clipboard()->text();
        // 部分程序分多次写入剪贴板，稍等文字出现
        if (text.isEmpty() && mCopyTicks < kCopyMaxTicks)
            return;
        mCopyTimer.stop();
        restoreClipboard();
        finish(text);
    } else if (mCopyTicks >= kCopyMaxTicks) {
        mCopyTimer.stop();
        delete mBackup;
        mBackup = nullptr;
        readByAutomation();
    }
}

bool SelectionWatcher::backupClipboard()
{
    QMimeData *backup = new QMimeData;
    bool hasContent = false;
    if (const QMimeData *current = QGuiApplication::clipboard()->mimeData()) {
        const QStringList formats = current->formats();
        for (const QString &format : formats) {
            const QByteArray data = current->data(format);
            hasContent = hasContent || !data.isEmpty();
            backup->setData(format, data);
        }
        if (current->hasImage()) {
            const QVariant image = current->imageData();
            hasContent = hasContent || image.isValid();
            backup->setImageData(image);
        }
    }
    // 剪贴板不为空却读不到内容：被其他程序占用，或是无法识别的格式
    if (!hasContent && CountClipboardFormats() > 0) {
        delete backup;
        return false;
    }
    mBackup = backup;
    return true;
}

void SelectionWatcher::restoreClipboard()
{
    QMimeData *backup = mBackup;
    mBackup = nullptr;
    if (backup->formats().isEmpty()) {
        delete backup;
        QGuiApplication::clipboard()->clear();
    } else {
        QGuiApplication::clipboard()->setMimeData(backup);
    }
}

void SelectionWatcher::readByAutomation()
{
    mPool.start([this]() {
        const QString text = automationSelection();
        QMetaObject::invokeMethod(this, [this, text]() { finish(text); }, Qt::QueuedConnection);
    });
}

void SelectionWatcher::finish(const QString &text)
{
    mFetching = false;
    emit textReady(text);
}
