#ifndef WORDSPEECH_H
#define WORDSPEECH_H

/**
 * @file WordSpeech.h
 * @brief 单词助手发音：使用 Windows 自带语音（SAPI）异步朗读英文
 */

#include <QString>

struct ISpVoice;

class WordSpeech
{
public:
    WordSpeech() = default;
    ~WordSpeech();
    WordSpeech(const WordSpeech &) = delete;
    WordSpeech &operator=(const WordSpeech &) = delete;

    // 朗读英文；会打断正在播放的内容。返回 false 表示系统语音不可用
    bool speak(const QString &text);
    void stop();

private:
    ISpVoice *mVoice = nullptr;
};

#endif // WORDSPEECH_H
