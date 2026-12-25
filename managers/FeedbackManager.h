#ifndef FEEDBACKMANAGER_H
#define FEEDBACKMANAGER_H

/**
 * @file FeedbackManager.h
 * @brief 用户反馈：签名请求反馈服务、图片上传、本地记录持久化、进度刷新与追加内容
 */

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QNetworkAccessManager>
#include <QSet>

class QNetworkReply;

class FeedbackManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList records READ records NOTIFY recordsChanged)
    Q_PROPERTY(QVariantList categories READ categories CONSTANT)
    Q_PROPERTY(bool submitting READ submitting NOTIFY submittingChanged)
    Q_PROPERTY(bool refreshingAll READ refreshingAll NOTIFY refreshingAllChanged)

public:
    explicit FeedbackManager(QObject *parent = nullptr);
    ~FeedbackManager();

    QVariantList records() const { return mRecords; }
    QVariantList categories() const;
    bool submitting() const { return mSubmitting; }
    bool refreshingAll() const { return mRefreshingAll; }

    Q_INVOKABLE QVariantMap record(int number) const;
    Q_INVOKABLE QString localFileUrl(const QString &path) const;
    Q_INVOKABLE QString localPathFromUrl(const QString &url) const;
    Q_INVOKABLE QString captureClipboardImage();
    Q_INVOKABLE void submitFeedback(const QString &category, const QString &title,
                                    const QString &content, const QString &contact,
                                    const QVariantList &diagnostics,
                                    const QStringList &imagePaths);
    Q_INVOKABLE void refreshRecord(int number);
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE void appendComment(int number, const QString &content,
                                   const QStringList &imagePaths);
    Q_INVOKABLE void removeRecord(int number);
    Q_INVOKABLE void clearRecords();

signals:
    void recordsChanged();
    void submittingChanged();
    void refreshingAllChanged();
    void submitFinished(bool ok, int number, const QString &message);
    void refreshFinished(int number, bool ok, const QString &message);
    void refreshAllFinished(int okCount, int failCount);
    void appendFinished(int number, bool ok, const QString &message);

private:
    QNetworkReply *sendRequest(const QString &method, const QString &path,
                               const QByteArray &body, const QByteArray &contentType,
                               const QString &action, const QVariantMap &context);
    QNetworkReply *sendRefresh(int number, bool batch);
    void onReplyFinished(QNetworkReply *reply, const QString &action,
                         const QVariantMap &context);
    void handleSubmitReply(QNetworkReply *reply, const QVariantMap &context);
    void handleRefreshReply(QNetworkReply *reply, const QVariantMap &context);
    void handleAppendReply(QNetworkReply *reply, const QVariantMap &context);
    void handleUploadReply(QNetworkReply *reply, const QVariantMap &context);
    void continueSubmitUpload();
    void sendCreateRequest();
    void continueAppendUpload();
    void sendAppendRequest();
    QString errorMessage(QNetworkReply *reply, const QByteArray &data, int statusCode,
                         const QString &fallback) const;
    int indexOfRecord(int number) const;
    void loadRecords();
    bool saveRecords() const;
    void setRecords(const QVariantList &records);
    void cleanupTempImages();

    QNetworkAccessManager *mNetwork;
    QVariantList mRecords;
    bool mSubmitting = false;
    bool mRefreshingAll = false;
    int mRefreshAllPending = 0;
    int mRefreshAllOk = 0;
    int mRefreshAllFail = 0;
    QSet<QNetworkReply *> mBatchRefreshReplies;

    // 提交反馈时的图片上传上下文
    QStringList mSubmitImagePaths;
    QStringList mSubmitUploadedIds;
    int mSubmitUploadIndex = 0;
    QVariantMap mSubmitContext;

    // 追加内容时的图片上传上下文
    int mAppendNumber = 0;
    QString mAppendContent;
    QStringList mAppendImagePaths;
    QStringList mAppendUploadedIds;
    int mAppendUploadIndex = 0;
    bool mAppendBusy = false;
};

#endif // FEEDBACKMANAGER_H
