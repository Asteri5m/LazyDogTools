/**
 * @file WordSpeech.cpp
 * @brief 单词助手发音实现
 */

#include "WordSpeech.h"
#include <QDebug>
#include <windows.h>
#include <sapi.h>

WordSpeech::~WordSpeech()
{
    if (mVoice)
        mVoice->Release();
}

bool WordSpeech::speak(const QString &text)
{
    if (text.trimmed().isEmpty())
        return false;

    // 主线程的 COM 环境由 Qt 初始化，这里按需创建语音对象
    if (!mVoice) {
        const HRESULT hr = CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_ALL,
                                            __uuidof(ISpVoice),
                                            reinterpret_cast<void **>(&mVoice));
        if (FAILED(hr)) {
            mVoice = nullptr;
            qWarning() << "系统语音初始化失败:" << Qt::hex << static_cast<quint32>(hr);
            return false;
        }
    }

    // langid 409 为美式英语，由系统自动选择已安装的英文语音
    const QString xml = QStringLiteral("<lang langid=\"409\">%1</lang>").arg(text.toHtmlEscaped());
    const HRESULT hr = mVoice->Speak(reinterpret_cast<LPCWSTR>(xml.utf16()),
                                     SPF_ASYNC | SPF_IS_XML | SPF_PURGEBEFORESPEAK, nullptr);
    if (FAILED(hr))
        qWarning() << "朗读失败:" << Qt::hex << static_cast<quint32>(hr);
    return SUCCEEDED(hr);
}

void WordSpeech::stop()
{
    if (mVoice)
        mVoice->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
}
