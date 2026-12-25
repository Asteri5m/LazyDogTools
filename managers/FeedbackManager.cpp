/**
 * @file FeedbackManager.cpp
 * @brief 用户反馈：签名请求反馈服务、图片上传、本地记录持久化、进度刷新与追加内容
 */

#include "FeedbackManager.h"
#include "utils/Constants.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QMimeData>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSysInfo>
#include <QUuid>
#include <QUrl>

namespace {

constexpr int kRecordsVersion = 1;

QString recordsFilePath()
{
    return QDir(QStringLiteral(DIR_DB)).filePath(QStringLiteral("Feedback.json"));
}

QString tempImagesDirPath()
{
    return QDir(QStringLiteral(DIR_DB)).filePath(QStringLiteral("feedback-tmp"));
}

QVariantMap parseJsonObject(const QByteArray &data)
{
    const QJsonDocument document = QJsonDocument::fromJson(data);
    return document.isObject() ? document.object().toVariantMap() : QVariantMap();
}

QVariantList normalizeStringList(const QVariant &raw)
{
    QVariantList out;
    for (const QVariant &value : raw.toList()) {
        const QString text = value.toString().trimmed();
        if (!text.isEmpty())
            out.append(text);
    }
    return out;
}

QVariantList normalizeComments(const QVariantList &raw)
{
    QVariantList out;
    for (const QVariant &value : raw) {
        const QVariantMap map = value.toMap();
        QVariantMap comment;
        comment.insert(QStringLiteral("id"), map.value(QStringLiteral("id")));
        comment.insert(QStringLiteral("body"), map.value(QStringLiteral("body")).toString());
        comment.insert(QStringLiteral("createdAt"), map.value(QStringLiteral("createdAt")).toString());
        QString source = map.value(QStringLiteral("source")).toString();
        if (source != QLatin1String("user"))
            source = QStringLiteral("maintainer");
        comment.insert(QStringLiteral("source"), source);
        comment.insert(QStringLiteral("images"), normalizeStringList(map.value(QStringLiteral("images"))));
        out.append(comment);
    }
    return out;
}

QByteArray imageContentType(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg"))
        return QByteArrayLiteral("image/jpeg");
    if (suffix == QLatin1String("gif"))
        return QByteArrayLiteral("image/gif");
    if (suffix == QLatin1String("webp"))
        return QByteArrayLiteral("image/webp");
    return QByteArrayLiteral("image/png");
}

} // namespace

FeedbackManager::FeedbackManager(QObject *parent)
    : QObject(parent)
    , mNetwork(new QNetworkAccessManager(this))
{
    cleanupTempImages();
    loadRecords();
}

FeedbackManager::~FeedbackManager() = default;

QVariantList FeedbackManager::categories() const
{
    const struct {
        const char *key;
        const char *label;
    } items[] = {
        { "bug", "问题反馈" },
        { "feature", "功能建议" },
        { "ui", "界面交互" },
        { "device", "设备适配" },
        { "other", "其他" }
    };
    QVariantList out;
    for (const auto &item : items) {
        QVariantMap map;
        map.insert(QStringLiteral("key"), QString::fromLatin1(item.key));
        map.insert(QStringLiteral("label"), QString::fromUtf8(item.label));
        out.append(map);
    }
    return out;
}

QVariantMap FeedbackManager::record(int number) const
{
    const int index = indexOfRecord(number);
    if (index < 0)
        return QVariantMap();
    return mRecords.at(index).toMap();
}

QString FeedbackManager::localFileUrl(const QString &path) const
{
    if (path.isEmpty())
        return QString();
    if (path.startsWith(QLatin1String("file:")) || path.startsWith(QLatin1String("http://"))
            || path.startsWith(QLatin1String("https://")))
        return path;
    return QUrl::fromLocalFile(path).toString();
}

QString FeedbackManager::localPathFromUrl(const QString &url) const
{
    if (url.startsWith(QLatin1String("file:")))
        return QUrl(url).toLocalFile();
    return url;
}

QString FeedbackManager::captureClipboardImage()
{
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard || !clipboard->mimeData() || !clipboard->mimeData()->hasImage())
        return QString();
    const QImage image = clipboard->image();
    if (image.isNull())
        return QString();

    QDir dir(tempImagesDirPath());
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
        return QString();
    const QString path = dir.filePath(QStringLiteral("clip_%1.png")
            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'))));
    if (!image.save(path, "PNG"))
        return QString();
    return path;
}

void FeedbackManager::cleanupTempImages()
{
    QDir dir(tempImagesDirPath());
    if (!dir.exists())
        return;
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-1);
    const QFileInfoList files = dir.entryInfoList(QDir::Files);
    for (const QFileInfo &info : files) {
        if (info.lastModified() < cutoff)
            QFile::remove(info.absoluteFilePath());
    }
}

int FeedbackManager::indexOfRecord(int number) const
{
    for (int i = 0; i < mRecords.size(); ++i) {
        if (mRecords.at(i).toMap().value(QStringLiteral("number")).toInt() == number)
            return i;
    }
    return -1;
}

void FeedbackManager::loadRecords()
{
    QFile file(recordsFilePath());
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject())
        return;
    const QVariantList list = document.object().value(QStringLiteral("records")).toArray().toVariantList();
    for (const QVariant &value : list) {
        const QVariantMap rec = value.toMap();
        if (rec.value(QStringLiteral("number")).toInt() > 0)
            mRecords.append(rec);
    }
}

bool FeedbackManager::saveRecords() const
{
    const QString path = recordsFilePath();
    QDir dir = QFileInfo(path).dir();
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        qWarning() << "无法创建反馈记录目录:" << dir.absolutePath();
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), kRecordsVersion);
    root.insert(QStringLiteral("records"), QJsonArray::fromVariantList(mRecords));

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "无法写入反馈记录:" << path;
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        qWarning() << "保存反馈记录失败:" << path;
        return false;
    }
    return true;
}

void FeedbackManager::setRecords(const QVariantList &records)
{
    mRecords = records;
    saveRecords();
    emit recordsChanged();
}

QNetworkReply *FeedbackManager::sendRequest(const QString &method, const QString &path,
                                            const QByteArray &body, const QByteArray &contentType,
                                            const QString &action, const QVariantMap &context)
{
    QUrl url(QStringLiteral(FEEDBACK_SERVER_URL));
    url.setPath(path);

    QNetworkRequest request(url);
    const QByteArray timestamp = QByteArray::number(QDateTime::currentSecsSinceEpoch());
    const QString nonce = QUuid::createUuid().toString(QUuid::WithoutBraces).remove(QLatin1Char('-'));
    const QByteArray bodyHash = QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex();
    const QByteArray canonical = method.toUtf8() + "\n" + path.toUtf8() + "\n" + timestamp
            + "\n" + nonce.toUtf8() + "\n" + bodyHash;
    QMessageAuthenticationCode mac(QCryptographicHash::Sha256,
                                   QByteArrayLiteral(FEEDBACK_CLIENT_SECRET));
    mac.addData(canonical);
    const QByteArray signature = mac.result().toHex();

    request.setRawHeader("X-LD-Client", QByteArrayLiteral(FEEDBACK_CLIENT_ID));
    request.setRawHeader("X-LD-Timestamp", timestamp);
    request.setRawHeader("X-LD-Nonce", nonce.toUtf8());
    request.setRawHeader("X-LD-Signature", signature);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QString::fromLatin1(contentType));
    request.setRawHeader("User-Agent", QByteArrayLiteral("LazyDogTools/") + QByteArrayLiteral(CURRENT_VERSION));
    request.setTransferTimeout(30000);

    QNetworkReply *reply = nullptr;
    if (method == QLatin1String("POST"))
        reply = mNetwork->post(request, body);
    else
        reply = mNetwork->get(request);
    if (!reply)
        return nullptr;

    connect(reply, &QNetworkReply::finished, this, [this, reply, action, context]() {
        onReplyFinished(reply, action, context);
        reply->deleteLater();
    });
    return reply;
}

QNetworkReply *FeedbackManager::sendRefresh(int number, bool batch)
{
    if (number <= 0 || indexOfRecord(number) < 0)
        return nullptr;
    QVariantMap context;
    context.insert(QStringLiteral("number"), number);
    context.insert(QStringLiteral("batch"), batch);
    QNetworkReply *reply = sendRequest(QStringLiteral("GET"),
                                       QStringLiteral("/api/v1/feedback/%1").arg(number),
                                       QByteArray(), QByteArrayLiteral("application/json"),
                                       QStringLiteral("refresh"), context);
    if (reply && batch) {
        mBatchRefreshReplies.insert(reply);
        ++mRefreshAllPending;
        connect(reply, &QObject::destroyed, this, [this, reply]() {
            mBatchRefreshReplies.remove(reply);
        });
    }
    return reply;
}

void FeedbackManager::submitFeedback(const QString &category, const QString &title,
                                     const QString &content, const QString &contact,
                                     const QVariantList &diagnostics,
                                     const QStringList &imagePaths)
{
    if (mSubmitting)
        return;
    mSubmitting = true;
    emit submittingChanged();

    mSubmitContext.clear();
    mSubmitContext.insert(QStringLiteral("category"), category);
    mSubmitContext.insert(QStringLiteral("title"), title);
    mSubmitContext.insert(QStringLiteral("content"), content);
    mSubmitContext.insert(QStringLiteral("contact"), contact);
    mSubmitContext.insert(QStringLiteral("diagnostics"), diagnostics);
    mSubmitImagePaths = imagePaths;
    mSubmitUploadedIds.clear();
    mSubmitUploadIndex = 0;
    continueSubmitUpload();
}

void FeedbackManager::continueSubmitUpload()
{
    if (mSubmitUploadIndex >= mSubmitImagePaths.size()) {
        sendCreateRequest();
        return;
    }
    const QString path = mSubmitImagePaths.at(mSubmitUploadIndex);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        mSubmitting = false;
        emit submittingChanged();
        emit submitFinished(false, 0, QStringLiteral("无法读取截图文件：%1").arg(QFileInfo(path).fileName()));
        return;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    QVariantMap context;
    context.insert(QStringLiteral("path"), path);
    context.insert(QStringLiteral("forSubmit"), true);
    QNetworkReply *reply = sendRequest(QStringLiteral("POST"), QStringLiteral("/api/v1/uploads"),
                                       bytes, imageContentType(path),
                                       QStringLiteral("upload-submit"), context);
    if (!reply) {
        mSubmitting = false;
        emit submittingChanged();
        emit submitFinished(false, 0, QStringLiteral("无法上传截图，请稍后重试"));
    }
}

void FeedbackManager::sendCreateRequest()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("category"), mSubmitContext.value(QStringLiteral("category")).toString());
    payload.insert(QStringLiteral("title"), mSubmitContext.value(QStringLiteral("title")).toString());
    payload.insert(QStringLiteral("content"), mSubmitContext.value(QStringLiteral("content")).toString());
    payload.insert(QStringLiteral("contact"), mSubmitContext.value(QStringLiteral("contact")).toString());
    payload.insert(QStringLiteral("appVersion"), QStringLiteral(CURRENT_VERSION));
    payload.insert(QStringLiteral("buildDate"), QStringLiteral(BUILD_DATE));
    payload.insert(QStringLiteral("os"), QSysInfo::prettyProductName());

    QJsonArray images;
    for (const QString &id : mSubmitUploadedIds)
        images.append(id);
    payload.insert(QStringLiteral("images"), images);

    QJsonArray diagnostics;
    const QVariantList diagList = mSubmitContext.value(QStringLiteral("diagnostics")).toList();
    for (const QVariant &value : diagList) {
        const QVariantMap map = value.toMap();
        QJsonObject item;
        item.insert(QStringLiteral("name"), map.value(QStringLiteral("name")).toString());
        item.insert(QStringLiteral("content"), map.value(QStringLiteral("content")).toString());
        diagnostics.append(item);
    }
    payload.insert(QStringLiteral("diagnostics"), diagnostics);

    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QNetworkReply *reply = sendRequest(QStringLiteral("POST"), QStringLiteral("/api/v1/feedback"),
                                       body, QByteArrayLiteral("application/json"),
                                       QStringLiteral("submit"), mSubmitContext);
    if (!reply) {
        mSubmitting = false;
        emit submittingChanged();
        emit submitFinished(false, 0, QStringLiteral("无法创建反馈请求，请稍后重试"));
    }
}

void FeedbackManager::refreshRecord(int number)
{
    sendRefresh(number, false);
}

void FeedbackManager::refreshAll()
{
    if (mRefreshingAll || mRecords.isEmpty())
        return;
    mRefreshingAll = true;
    mRefreshAllPending = 0;
    mRefreshAllOk = 0;
    mRefreshAllFail = 0;
    emit refreshingAllChanged();

    for (const QVariant &value : mRecords) {
        const int number = value.toMap().value(QStringLiteral("number")).toInt();
        sendRefresh(number, true);
    }
    if (mRefreshAllPending == 0) {
        mRefreshingAll = false;
        emit refreshingAllChanged();
        emit refreshAllFinished(0, 0);
    }
}

void FeedbackManager::appendComment(int number, const QString &content,
                                    const QStringList &imagePaths)
{
    if (mAppendBusy)
        return;
    mAppendBusy = true;
    mAppendNumber = number;
    mAppendContent = content;
    mAppendImagePaths = imagePaths;
    mAppendUploadedIds.clear();
    mAppendUploadIndex = 0;
    continueAppendUpload();
}

void FeedbackManager::continueAppendUpload()
{
    if (mAppendUploadIndex >= mAppendImagePaths.size()) {
        sendAppendRequest();
        return;
    }
    const QString path = mAppendImagePaths.at(mAppendUploadIndex);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        mAppendBusy = false;
        emit appendFinished(mAppendNumber, false,
                            QStringLiteral("无法读取截图文件：%1").arg(QFileInfo(path).fileName()));
        return;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    QVariantMap context;
    context.insert(QStringLiteral("path"), path);
    context.insert(QStringLiteral("forSubmit"), false);
    QNetworkReply *reply = sendRequest(QStringLiteral("POST"), QStringLiteral("/api/v1/uploads"),
                                       bytes, imageContentType(path),
                                       QStringLiteral("upload-append"), context);
    if (!reply) {
        mAppendBusy = false;
        emit appendFinished(mAppendNumber, false, QStringLiteral("无法上传截图，请稍后重试"));
    }
}

void FeedbackManager::sendAppendRequest()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("content"), mAppendContent);
    QJsonArray images;
    for (const QString &id : mAppendUploadedIds)
        images.append(id);
    payload.insert(QStringLiteral("images"), images);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QVariantMap context;
    context.insert(QStringLiteral("number"), mAppendNumber);
    context.insert(QStringLiteral("content"), mAppendContent);

    QNetworkReply *reply = sendRequest(QStringLiteral("POST"),
                                       QStringLiteral("/api/v1/feedback/%1/comments").arg(mAppendNumber),
                                       body, QByteArrayLiteral("application/json"),
                                       QStringLiteral("append"), context);
    if (!reply) {
        mAppendBusy = false;
        emit appendFinished(mAppendNumber, false, QStringLiteral("无法创建追加请求，请稍后重试"));
    }
}

void FeedbackManager::removeRecord(int number)
{
    const int index = indexOfRecord(number);
    if (index < 0)
        return;
    QVariantList next = mRecords;
    next.removeAt(index);
    setRecords(next);
}

void FeedbackManager::clearRecords()
{
    if (mRecords.isEmpty())
        return;
    setRecords(QVariantList());
}

void FeedbackManager::onReplyFinished(QNetworkReply *reply, const QString &action,
                                      const QVariantMap &context)
{
    if (action == QLatin1String("submit"))
        handleSubmitReply(reply, context);
    else if (action == QLatin1String("refresh"))
        handleRefreshReply(reply, context);
    else if (action == QLatin1String("append"))
        handleAppendReply(reply, context);
    else if (action == QLatin1String("upload-submit") || action == QLatin1String("upload-append"))
        handleUploadReply(reply, context);
}

QString FeedbackManager::errorMessage(QNetworkReply *reply, const QByteArray &data,
                                      int statusCode, const QString &fallback) const
{
    const QVariantMap obj = parseJsonObject(data);
    const QString serverError = obj.value(QStringLiteral("error")).toString().trimmed();
    if (!serverError.isEmpty())
        return serverError;

    if (statusCode <= 0) {
        if (reply && reply->error() == QNetworkReply::OperationCanceledError)
            return QStringLiteral("请求超时，请稍后重试");
        return QStringLiteral("无法连接到服务器，请检查网络后重试");
    }
    switch (statusCode) {
    case 400:
        return QStringLiteral("反馈内容格式不正确，请检查后重试");
    case 401:
        return QStringLiteral("请求校验失败，请更新程序或稍后重试");
    case 403:
        return QStringLiteral("请求被暂时限制，请稍后重试");
    case 404:
        return QStringLiteral("反馈不存在或已被删除");
    case 409:
        return QStringLiteral("该反馈已关闭，无法追加内容");
    case 413:
        return QStringLiteral("内容或图片过大，请精简后重试");
    case 429:
        return QStringLiteral("操作过于频繁，请稍后再试");
    default:
        if (statusCode >= 500)
            return QStringLiteral("反馈服务暂时不可用，请稍后重试");
        return fallback;
    }
}

void FeedbackManager::handleUploadReply(QNetworkReply *reply, const QVariantMap &context)
{
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    const bool ok = statusCode == 201;
    const QVariantMap obj = ok ? parseJsonObject(data) : QVariantMap();
    const QString id = obj.value(QStringLiteral("id")).toString();

    const bool forSubmit = context.value(QStringLiteral("forSubmit")).toBool();

    if (!ok || id.isEmpty()) {
        const QString message = errorMessage(reply, data, statusCode,
                                             QStringLiteral("截图上传失败，请稍后重试"));
        if (forSubmit) {
            mSubmitting = false;
            emit submittingChanged();
            emit submitFinished(false, 0, message);
        } else {
            const int number = mAppendNumber;
            mAppendBusy = false;
            emit appendFinished(number, false, message);
        }
        return;
    }

    if (forSubmit) {
        mSubmitUploadedIds.append(id);
        ++mSubmitUploadIndex;
        continueSubmitUpload();
    } else {
        mAppendUploadedIds.append(id);
        ++mAppendUploadIndex;
        continueAppendUpload();
    }
}

void FeedbackManager::handleSubmitReply(QNetworkReply *reply, const QVariantMap &context)
{
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    const bool ok = statusCode == 201;

    mSubmitting = false;
    emit submittingChanged();

    if (!ok) {
        const QString message = errorMessage(reply, data, statusCode,
                                             QStringLiteral("提交反馈失败，请稍后重试"));
        qWarning() << "提交反馈失败:" << statusCode << message;
        emit submitFinished(false, 0, message);
        return;
    }

    const QVariantMap obj = parseJsonObject(data);
    const int number = obj.value(QStringLiteral("number")).toInt();
    if (number <= 0) {
        emit submitFinished(false, 0, QStringLiteral("服务器返回异常，请稍后重试"));
        return;
    }

    const QString category = context.value(QStringLiteral("category")).toString();
    const QString label = obj.value(QStringLiteral("categoryLabel")).toString();
    const QString createdAt = obj.value(QStringLiteral("createdAt")).toString();
    const QString state = obj.value(QStringLiteral("state")).toString();

    QVariantMap rec;
    rec.insert(QStringLiteral("number"), number);
    rec.insert(QStringLiteral("title"), context.value(QStringLiteral("title")).toString());
    rec.insert(QStringLiteral("category"), category);
    rec.insert(QStringLiteral("categoryLabel"), label.isEmpty() ? category : label);
    rec.insert(QStringLiteral("content"), context.value(QStringLiteral("content")).toString());
    rec.insert(QStringLiteral("createdAt"), createdAt);
    rec.insert(QStringLiteral("updatedAt"), createdAt);
    rec.insert(QStringLiteral("state"), state.isEmpty() ? QStringLiteral("open") : state);
    rec.insert(QStringLiteral("stateReason"), QString());
    rec.insert(QStringLiteral("closedAt"), QString());
    rec.insert(QStringLiteral("locked"), false);
    rec.insert(QStringLiteral("canAppend"), state.isEmpty() || state == QLatin1String("open"));
    rec.insert(QStringLiteral("url"), obj.value(QStringLiteral("url")).toString());
    rec.insert(QStringLiteral("images"), normalizeStringList(obj.value(QStringLiteral("images"))));
    rec.insert(QStringLiteral("comments"), QVariantList());

    QVariantList next = mRecords;
    next.prepend(rec);
    setRecords(next);
    emit submitFinished(true, number, QStringLiteral("反馈已提交，Issue #%1").arg(number));
}

void FeedbackManager::handleRefreshReply(QNetworkReply *reply, const QVariantMap &context)
{
    const int number = context.value(QStringLiteral("number")).toInt();
    const bool batch = context.value(QStringLiteral("batch")).toBool();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    const bool ok = statusCode == 200;

    if (batch) {
        mBatchRefreshReplies.remove(reply);
        if (mRefreshAllPending > 0)
            --mRefreshAllPending;
        if (ok)
            ++mRefreshAllOk;
        else
            ++mRefreshAllFail;
    }

    if (!ok) {
        const QString message = errorMessage(reply, data, statusCode,
                                             QStringLiteral("刷新处理进度失败"));
        emit refreshFinished(number, false, message);
        if (batch && mRefreshingAll && mRefreshAllPending == 0) {
            mRefreshingAll = false;
            emit refreshingAllChanged();
            emit refreshAllFinished(mRefreshAllOk, mRefreshAllFail);
        }
        return;
    }

    const QVariantMap obj = parseJsonObject(data);
    const int index = indexOfRecord(number);
    if (index >= 0) {
        QVariantMap rec = mRecords.at(index).toMap();
        const QString state = obj.value(QStringLiteral("state")).toString();
        if (!state.isEmpty())
            rec.insert(QStringLiteral("state"), state);
        if (obj.contains(QStringLiteral("stateReason")))
            rec.insert(QStringLiteral("stateReason"), obj.value(QStringLiteral("stateReason")).toString());
        if (obj.contains(QStringLiteral("locked")))
            rec.insert(QStringLiteral("locked"), obj.value(QStringLiteral("locked")).toBool());
        if (obj.contains(QStringLiteral("closedAt")))
            rec.insert(QStringLiteral("closedAt"), obj.value(QStringLiteral("closedAt")).toString());
        if (obj.contains(QStringLiteral("updatedAt")))
            rec.insert(QStringLiteral("updatedAt"), obj.value(QStringLiteral("updatedAt")).toString());
        if (obj.contains(QStringLiteral("canAppend")))
            rec.insert(QStringLiteral("canAppend"), obj.value(QStringLiteral("canAppend")).toBool());
        else
            rec.insert(QStringLiteral("canAppend"),
                       state == QLatin1String("open") && !rec.value(QStringLiteral("locked")).toBool());
        if (obj.contains(QStringLiteral("comments")))
            rec.insert(QStringLiteral("comments"), normalizeComments(obj.value(QStringLiteral("comments")).toList()));
        QVariantList next = mRecords;
        next[index] = rec;
        mRecords = next;
        saveRecords();
        emit recordsChanged();
    }
    emit refreshFinished(number, true, QString());

    if (batch && mRefreshingAll && mRefreshAllPending == 0) {
        mRefreshingAll = false;
        emit refreshingAllChanged();
        emit refreshAllFinished(mRefreshAllOk, mRefreshAllFail);
    }
}

void FeedbackManager::handleAppendReply(QNetworkReply *reply, const QVariantMap &context)
{
    const int number = context.value(QStringLiteral("number")).toInt();
    const QString content = context.value(QStringLiteral("content")).toString();
    const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    const bool ok = statusCode == 201;
    mAppendBusy = false;

    if (!ok) {
        const QString message = errorMessage(reply, data, statusCode,
                                             QStringLiteral("追加内容失败，请稍后重试"));
        if (statusCode == 409) {
            const int index = indexOfRecord(number);
            if (index >= 0) {
                QVariantMap rec = mRecords.at(index).toMap();
                rec.insert(QStringLiteral("state"), QStringLiteral("closed"));
                rec.insert(QStringLiteral("canAppend"), false);
                QVariantList next = mRecords;
                next[index] = rec;
                mRecords = next;
                saveRecords();
                emit recordsChanged();
            }
        }
        qWarning() << "追加反馈失败:" << number << statusCode << message;
        emit appendFinished(number, false, message);
        return;
    }

    const QVariantMap obj = parseJsonObject(data);
    const int index = indexOfRecord(number);
    if (index >= 0) {
        QVariantMap rec = mRecords.at(index).toMap();
        QVariantList comments = rec.value(QStringLiteral("comments")).toList();
        QVariantMap comment;
        comment.insert(QStringLiteral("id"), obj.value(QStringLiteral("id")));
        comment.insert(QStringLiteral("body"), obj.value(QStringLiteral("body")).toString().isEmpty()
                       ? content : obj.value(QStringLiteral("body")).toString());
        comment.insert(QStringLiteral("createdAt"), obj.value(QStringLiteral("createdAt")).toString());
        comment.insert(QStringLiteral("source"), QStringLiteral("user"));
        comment.insert(QStringLiteral("images"), normalizeStringList(obj.value(QStringLiteral("images"))));
        comments.append(comment);
        rec.insert(QStringLiteral("comments"), comments);
        rec.insert(QStringLiteral("updatedAt"), obj.value(QStringLiteral("createdAt")).toString());
        QVariantList next = mRecords;
        next[index] = rec;
        mRecords = next;
        saveRecords();
        emit recordsChanged();
    }
    emit appendFinished(number, true, QStringLiteral("已追加内容"));
}
