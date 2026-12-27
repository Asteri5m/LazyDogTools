/**
 * @file WordLlmClient.cpp
 * @brief 单词助手大模型客户端实现
 */

#include "WordLlmClient.h"
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

namespace {

constexpr int kTimeoutMs = 90000;

// 明文 HTTP 会泄露密钥，仅允许本机或局域网（例如自建的 Ollama）
bool isLocalHost(const QString &host)
{
    if (host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
        return true;
    const QHostAddress address(host);
    return !address.isNull() && (address.isLoopback() || address.isPrivateUse());
}

} // namespace

WordLlmClient::WordLlmClient(QObject *parent)
    : QObject(parent)
    , mNetwork(new QNetworkAccessManager(this))
{
}

QUrl WordLlmClient::resolveUrl(const QString &baseUrl, const QString &path, QString *error)
{
    QString base = baseUrl.trimmed();
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    // 允许直接粘贴完整的对话接口地址
    const QString chatPath = QStringLiteral("/chat/completions");
    if (base.endsWith(chatPath))
        base.chop(chatPath.size());

    if (base.isEmpty()) {
        *error = QStringLiteral("还没有填写 API 地址，请到“偏好”中设置");
        return {};
    }
    const QUrl url(base + path, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty()
            || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
        *error = QStringLiteral("API 地址格式不正确，应以 https:// 开头");
        return {};
    }
    if (url.scheme() == QLatin1String("http") && !isLocalHost(url.host())) {
        *error = QStringLiteral("为避免密钥泄露，非本机地址必须使用 https://");
        return {};
    }
    error->clear();
    return url;
}

QNetworkRequest WordLlmClient::buildRequest(const QUrl &url, const QString &apiKey)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!apiKey.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + apiKey.toUtf8());
    // 不跟随重定向，避免把密钥带到其他站点
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(kTimeoutMs);
    return request;
}

QString WordLlmClient::describeError(QNetworkReply *reply, const QByteArray &body)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error() == QNetworkReply::NoError && status >= 200 && status < 300)
        return {};

    QString detail;
    const QJsonValue errorValue = QJsonDocument::fromJson(body).object().value(QLatin1String("error"));
    if (errorValue.isObject())
        detail = errorValue.toObject().value(QLatin1String("message")).toString();
    else if (errorValue.isString())
        detail = errorValue.toString();
    detail = detail.simplified().left(160);

    QString message;
    switch (status) {
    case 0:
        message = reply->error() == QNetworkReply::OperationCanceledError
                ? QStringLiteral("请求超时，请检查网络或稍后重试")
                : QStringLiteral("网络连接失败，请检查网络和 API 地址");
        break;
    case 401:
    case 403:
        message = QStringLiteral("API 密钥无效或没有权限");
        break;
    case 402:
        message = QStringLiteral("API 账户余额不足");
        break;
    case 404:
        message = QStringLiteral("接口不存在，请检查 API 地址和模型名称");
        break;
    case 429:
        message = QStringLiteral("请求过于频繁或额度已用完，请稍后重试");
        break;
    default:
        message = status >= 500 ? QStringLiteral("API 服务暂时不可用（%1）").arg(status)
                                : QStringLiteral("请求失败（%1）").arg(status);
        break;
    }
    return detail.isEmpty() ? message : message + QStringLiteral("：") + detail;
}

QNetworkReply *WordLlmClient::chat(const Endpoint &endpoint, const QJsonArray &messages,
                                   ChatCallback callback)
{
    QString error;
    const QUrl url = resolveUrl(endpoint.baseUrl, QStringLiteral("/chat/completions"), &error);
    if (error.isEmpty() && endpoint.model.trimmed().isEmpty())
        error = QStringLiteral("还没有填写模型名称，请到“偏好”中设置");
    if (!error.isEmpty()) {
        callback(QString(), error);
        return nullptr;
    }

    const QJsonObject body {
        { QStringLiteral("model"), endpoint.model.trimmed() },
        { QStringLiteral("messages"), messages },
        { QStringLiteral("stream"), false }
    };
    QNetworkReply *reply = mNetwork->post(buildRequest(url, endpoint.apiKey),
                                          QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        const QString failure = describeError(reply, data);
        if (!failure.isEmpty()) {
            callback(QString(), failure);
            return;
        }
        const QJsonArray choices = QJsonDocument::fromJson(data).object()
                .value(QLatin1String("choices")).toArray();
        const QString content = choices.isEmpty() ? QString()
                : choices.at(0).toObject().value(QLatin1String("message")).toObject()
                  .value(QLatin1String("content")).toString().trimmed();
        if (content.isEmpty())
            callback(QString(), QStringLiteral("模型没有返回内容，请重试或更换模型"));
        else
            callback(content, QString());
    });
    return reply;
}

QNetworkReply *WordLlmClient::fetchModels(const Endpoint &endpoint, ModelsCallback callback)
{
    QString error;
    const QUrl url = resolveUrl(endpoint.baseUrl, QStringLiteral("/models"), &error);
    if (!error.isEmpty()) {
        callback({}, error);
        return nullptr;
    }
    QNetworkReply *reply = mNetwork->get(buildRequest(url, endpoint.apiKey));
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        const QString failure = describeError(reply, data);
        QStringList models;
        const QJsonArray items = QJsonDocument::fromJson(data).object()
                .value(QLatin1String("data")).toArray();
        for (const QJsonValue &item : items) {
            const QString id = item.toObject().value(QLatin1String("id")).toString();
            // 下拉框会把带标签的文字当作富文本，正常的模型名不含尖括号
            if (!id.isEmpty() && !id.contains(QLatin1Char('<')))
                models.append(id);
        }
        models.sort(Qt::CaseInsensitive);
        if (failure.isEmpty() && models.isEmpty())
            callback({}, QStringLiteral("该服务没有提供模型列表，请手动填写模型名称"));
        else
            callback(models, failure);
    });
    return reply;
}

void WordLlmClient::cancel(QPointer<QNetworkReply> &reply)
{
    if (reply) {
        reply->disconnect();
        reply->abort();
        reply->deleteLater();
    }
    reply.clear();
}

QJsonObject WordLlmClient::extractJson(const QString &content)
{
    static const QRegularExpression think(QStringLiteral("<think>.*?</think>"),
                                          QRegularExpression::DotMatchesEverythingOption);
    QString text = content;
    text.remove(think);
    const qsizetype begin = text.indexOf(QLatin1Char('{'));
    const qsizetype end = text.lastIndexOf(QLatin1Char('}'));
    if (begin < 0 || end <= begin)
        return {};
    return QJsonDocument::fromJson(text.mid(begin, end - begin + 1).toUtf8()).object();
}
