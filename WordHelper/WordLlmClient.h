#ifndef WORDLLMCLIENT_H
#define WORDLLMCLIENT_H

/**
 * @file WordLlmClient.h
 * @brief 单词助手大模型客户端：对接 OpenAI 兼容接口
 */

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;

class WordLlmClient : public QObject
{
    Q_OBJECT
public:
    struct Endpoint {
        QString baseUrl;
        QString apiKey;
        QString model;
    };
    // error 为空表示成功
    using ChatCallback = std::function<void(const QString &content, const QString &error)>;
    using ModelsCallback = std::function<void(const QStringList &models, const QString &error)>;

    explicit WordLlmClient(QObject *parent = nullptr);

    // 返回的请求可用 cancel() 取消，取消后不会再触发回调；参数有误时返回 nullptr 并立即回调
    QNetworkReply *chat(const Endpoint &endpoint, const QJsonArray &messages, ChatCallback callback);
    QNetworkReply *fetchModels(const Endpoint &endpoint, ModelsCallback callback);
    static void cancel(QPointer<QNetworkReply> &reply);

    // 由用户填写的地址得到具体接口地址；不合法时 error 给出原因
    static QUrl resolveUrl(const QString &baseUrl, const QString &path, QString *error);
    // 从模型回复中提取 JSON 对象，兼容思考内容、代码块和前后多余文字
    static QJsonObject extractJson(const QString &content);

private:
    QNetworkAccessManager *mNetwork;

    static QNetworkRequest buildRequest(const QUrl &url, const QString &apiKey);
    static QString describeError(QNetworkReply *reply, const QByteArray &body);
};

#endif // WORDLLMCLIENT_H
