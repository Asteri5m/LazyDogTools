#ifndef WORDHELPER_H
#define WORDHELPER_H

/**
 * @file WordHelper.h
 * @brief 单词助手：大模型查词学习 + 不定时弹窗复习 + 划词翻译
 *
 * 同时作为 QML 后端的门面，提供查词、追问、单词本、复习弹窗与偏好配置。
 */

#include "models/ToolModel.h"
#include "SelectionWatcher.h"
#include "WordLlmClient.h"
#include "WordSpeech.h"
#include "WordStore.h"
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class WordHelper : public ToolModel
{
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)
    // 查词
    Q_PROPERTY(bool busy READ busy NOTIFY lookupChanged)
    Q_PROPERTY(QString lookupError READ lookupError NOTIFY lookupChanged)
    Q_PROPERTY(QVariantMap card READ card NOTIFY lookupChanged)
    // 追问
    Q_PROPERTY(bool chatBusy READ chatBusy NOTIFY chatChanged)
    Q_PROPERTY(QString chatError READ chatError NOTIFY chatChanged)
    Q_PROPERTY(QVariantList chatMessages READ chatMessages NOTIFY chatChanged)
    // API
    Q_PROPERTY(bool configured READ configured NOTIFY apiChanged)
    Q_PROPERTY(bool hasApiKey READ hasApiKey NOTIFY apiChanged)
    // 弹窗复习
    Q_PROPERTY(int todayCount READ todayCount NOTIFY reviewStateChanged)
    Q_PROPERTY(bool pausedToday READ pausedToday NOTIFY reviewStateChanged)
    // 划词翻译：state 为 hidden / button / busy / done / error
    Q_PROPERTY(QVariantMap quick READ quick NOTIFY quickChanged)

public:
    explicit WordHelper(QObject *parent = nullptr);
    ~WordHelper();

    bool isActive() const { return mActive; }
    bool busy() const { return !mLookupReply.isNull(); }
    QString lookupError() const { return mLookupError; }
    QVariantMap card() const { return mCard; }
    bool chatBusy() const { return !mChatReply.isNull(); }
    QString chatError() const { return mChatError; }
    QVariantList chatMessages() const { return mChat; }
    bool configured() const;
    bool hasApiKey() const;
    int todayCount() const;
    bool pausedToday() const;
    QVariantMap quick() const { return mQuick; }

public slots:
    void activate() override;
    void deactivate() override;
    void hotKeyEvent(const QString &event) override;

    // ============ QML 后端接口 ============

    // 偏好配置
    Q_INVOKABLE QString queryConfig(const QString &key) const;
    Q_INVOKABLE void setConfig(const QString &key, const QString &value);
    // 密钥只写不读：加密后保存，界面仅能得知是否已设置
    Q_INVOKABLE bool setApiKey(const QString &key);
    Q_INVOKABLE void testConnection();
    Q_INVOKABLE void fetchModels();

    // 查词：单词本中已有时直接读取本地内容，不重复请求
    Q_INVOKABLE void lookup(const QString &input);
    Q_INVOKABLE void regenerate();
    Q_INVOKABLE void cancelLookup();
    Q_INVOKABLE void ask(const QString &question);
    Q_INVOKABLE void saveCard();
    Q_INVOKABLE void speak(const QString &text);

    // 单词本
    Q_INVOKABLE QVariantList words(const QString &search, int filter) const;
    Q_INVOKABLE int wordCount() const;
    Q_INVOKABLE void openWord(qint64 id);
    Q_INVOKABLE void removeWord(qint64 id);
    Q_INVOKABLE void setMastered(qint64 id, bool mastered);
    Q_INVOKABLE void addSamples();

    // 弹窗复习
    Q_INVOKABLE void reviewNow();
    Q_INVOKABLE void submitReview(qint64 id, const QString &grade);
    Q_INVOKABLE void studyFromPopup(qint64 id);
    Q_INVOKABLE void setPausedToday(bool paused);
    Q_INVOKABLE QRect popupArea() const;
    // 指定坐标所在屏幕的可用区域；屏幕已断开时回退到主屏幕
    Q_INVOKABLE QRect popupAreaAt(int x, int y) const;

    // 划词翻译
    Q_INVOKABLE void quickQuery();
    Q_INVOKABLE void quickClose();
    Q_INVOKABLE void quickExpand();
    Q_INVOKABLE void quickCopy();

signals:
    void activeChanged();
    void configChanged(const QString &key, const QString &value);
    void lookupChanged();
    void chatChanged();
    void apiChanged();
    void wordsChanged();
    void reviewStateChanged();
    void quickChanged();
    // 请求弹出复习卡片
    void reviewRequested(const QVariantMap &item);
    // 请求主窗口切换到学习页
    void studyPageRequested();
    void connectionTested(bool ok, const QString &message);
    void modelsFetched(const QStringList &models, const QString &error);

private:
    WordStore mStore;
    WordLlmClient *mClient;
    WordSpeech mSpeech;
    QMap<QString, QString> mDefaults;
    QTimer mReviewTimer;
    bool mActive = false;

    QPointer<QNetworkReply> mLookupReply;
    QString mLookupError;
    QVariantMap mCard;

    QPointer<QNetworkReply> mChatReply;
    QString mChatError;
    QVariantList mChat;

    SelectionWatcher *mWatcher;
    QPointer<QNetworkReply> mQuickReply;
    QVariantMap mQuick;

    WordLlmClient::Endpoint endpoint() const;
    QString profilePrompt() const;
    void requestLookup(const QString &kind, const QString &text);
    void showCard(const QVariantMap &card);
    void resetChat();
    void handleLookupResult(const QString &kind, const QString &input,
                            const QString &content, const QString &error);
    // 解析查词结果并按规则入库，返回失败原因，成功时为空
    QString parseLookup(const QString &kind, const QString &input,
                        const QString &content, WordEntry *entry);

    void updateSelectionWatcher();
    void onSelected(const QPoint &pos);
    void onQuickText(const QString &rawText);
    void quickLookupWord(const QString &word);
    void quickTranslate(const QString &text);
    void quickShowWord(const WordEntry &entry);
    void quickFail(const QString &error);

    void scheduleReview();
    void onReviewTimeout();
    void showReview(const WordEntry &entry);

    static qint64 now();
    static QVariantMap entryToMap(const WordEntry &entry);
};

#endif // WORDHELPER_H
