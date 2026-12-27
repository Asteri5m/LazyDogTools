/**
 * @file WordStore.cpp
 * @brief 单词助手数据层实现
 */

#include "WordStore.h"
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

constexpr qint64 kMinute = 60;
constexpr qint64 kHour = 60 * kMinute;
constexpr qint64 kDay = 24 * kHour;

// 新词与“不认识”的词 10 分钟后即可再次出现，“模糊”的 4 小时后再来
constexpr qint64 kRelearnDelay = 10 * kMinute;
constexpr qint64 kFuzzyDelay = 4 * kHour;
// 没有到期内容时，随机抽取的条目至少间隔这么久才会重复
constexpr qint64 kRandomRepeatGap = 2 * kHour;
// 每次“认识”后进入下一阶段，间隔逐步拉长
constexpr int kStageDays[] = { 1, 2, 4, 7, 15, 30, 60 };
constexpr int kStageCount = static_cast<int>(sizeof(kStageDays) / sizeof(kStageDays[0]));

const char *const kColumns = "id, kind, text, data, created_at, due_at, last_shown_at, "
                             "stage, reviews, mastered";

WordEntry readEntry(const QSqlQuery &query)
{
    WordEntry entry;
    entry.id = query.value(0).toLongLong();
    entry.kind = query.value(1).toString();
    entry.text = query.value(2).toString();
    entry.data = QJsonDocument::fromJson(query.value(3).toString().toUtf8()).object();
    entry.createdAt = query.value(4).toLongLong();
    entry.dueAt = query.value(5).toLongLong();
    entry.lastShownAt = query.value(6).toLongLong();
    entry.stage = query.value(7).toInt();
    entry.reviews = query.value(8).toInt();
    entry.mastered = query.value(9).toInt() != 0;
    return entry;
}

// 只搜索讲解内容，不匹配字段名和词性
bool containsText(const QJsonValue &value, const QString &search)
{
    if (value.isString())
        return value.toString().contains(search, Qt::CaseInsensitive);
    if (value.isArray()) {
        const QJsonArray items = value.toArray();
        for (const QJsonValue &item : items) {
            if (containsText(item, search))
                return true;
        }
    } else if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            if (it.key() != QLatin1String("pos") && containsText(it.value(), search))
                return true;
        }
    }
    return false;
}

bool run(QSqlQuery &query, const char *action)
{
    if (query.exec())
        return true;
    qWarning() << "单词本操作失败:" << action << query.lastError().text();
    return false;
}

} // namespace

WordStore::~WordStore()
{
    if (mConnectionName.isEmpty())
        return;
    mdb.close();
    mdb = QSqlDatabase();
    QSqlDatabase::removeDatabase(mConnectionName);
}

bool WordStore::open(const QString &filePath, const QString &connectionName)
{
    mConnectionName = connectionName;
    mdb = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    mdb.setDatabaseName(filePath);
    if (!mdb.open()) {
        qCritical() << "单词助手数据库打开失败:" << mdb.lastError().text();
        return false;
    }

    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS config ("
                       "key TEXT PRIMARY KEY, value TEXT)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS words ("
                       "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "kind TEXT NOT NULL,"
                       "text TEXT NOT NULL COLLATE NOCASE,"
                       "data TEXT NOT NULL,"
                       "created_at INTEGER NOT NULL,"
                       "due_at INTEGER NOT NULL,"
                       "last_shown_at INTEGER NOT NULL DEFAULT 0,"
                       "stage INTEGER NOT NULL DEFAULT 0,"
                       "reviews INTEGER NOT NULL DEFAULT 0,"
                       "mastered INTEGER NOT NULL DEFAULT 0,"
                       "UNIQUE (kind, text))")
    };
    for (const QString &sql : statements) {
        QSqlQuery query(mdb);
        if (!query.exec(sql)) {
            qCritical() << "单词助手建表失败:" << query.lastError().text();
            return false;
        }
    }
    return true;
}

QString WordStore::config(const QString &key, const QString &fallback) const
{
    if (!mdb.isOpen())
        return fallback;
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT value FROM config WHERE key = ?"));
    query.addBindValue(key);
    return run(query, "读取配置") && query.next() ? query.value(0).toString() : fallback;
}

bool WordStore::setConfig(const QString &key, const QString &value)
{
    if (!mdb.isOpen())
        return false;
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO config (key, value) VALUES (?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    return run(query, "保存配置");
}

WordEntry WordStore::selectOne(const QString &where, const QVariantList &binds) const
{
    if (!mdb.isOpen())
        return {};
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT %1 FROM words WHERE %2")
                  .arg(QLatin1String(kColumns), where));
    for (const QVariant &value : binds)
        query.addBindValue(value);
    return run(query, "查询") && query.next() ? readEntry(query) : WordEntry();
}

qint64 WordStore::upsert(const QString &kind, const QString &text, const QJsonObject &data,
                         qint64 now)
{
    const QString trimmed = text.trimmed();
    if (!mdb.isOpen() || trimmed.isEmpty())
        return 0;

    const QString json = QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("INSERT INTO words (kind, text, data, created_at, due_at) "
                                 "VALUES (?, ?, ?, ?, ?) "
                                 "ON CONFLICT (kind, text) DO UPDATE SET data = excluded.data"));
    query.addBindValue(kind);
    query.addBindValue(trimmed);
    query.addBindValue(json);
    query.addBindValue(now);
    query.addBindValue(now + kRelearnDelay);
    if (!run(query, "保存单词"))
        return 0;
    return find(kind, trimmed).id;
}

WordEntry WordStore::find(const QString &kind, const QString &text) const
{
    return selectOne(QStringLiteral("kind = ? AND text = ?"), { kind, text.trimmed() });
}

WordEntry WordStore::get(qint64 id) const
{
    return selectOne(QStringLiteral("id = ?"), { id });
}

QList<WordEntry> WordStore::list(const QString &search, Filter filter) const
{
    QList<WordEntry> result;
    if (!mdb.isOpen())
        return result;

    QString where = QStringLiteral("1 = 1");
    if (filter == Learning)
        where = QStringLiteral("mastered = 0");
    else if (filter == Mastered)
        where = QStringLiteral("mastered = 1");

    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT %1 FROM words WHERE %2 "
                                 "ORDER BY created_at DESC, id DESC")
                  .arg(QLatin1String(kColumns), where));
    if (!run(query, "列出单词"))
        return result;
    const QString keyword = search.trimmed();
    while (query.next()) {
        const WordEntry entry = readEntry(query);
        if (keyword.isEmpty() || entry.text.contains(keyword, Qt::CaseInsensitive)
                || containsText(entry.data, keyword))
            result.append(entry);
    }
    return result;
}

int WordStore::count() const
{
    if (!mdb.isOpen())
        return 0;
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT COUNT(*) FROM words"));
    return run(query, "统计") && query.next() ? query.value(0).toInt() : 0;
}

bool WordStore::remove(qint64 id)
{
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("DELETE FROM words WHERE id = ?"));
    query.addBindValue(id);
    return run(query, "删除单词");
}

bool WordStore::setMastered(qint64 id, bool mastered, qint64 now)
{
    // 取消“已掌握”时从头开始复习
    QSqlQuery query(mdb);
    query.prepare(mastered
                  ? QStringLiteral("UPDATE words SET mastered = 1 WHERE id = ?")
                  : QStringLiteral("UPDATE words SET mastered = 0, stage = 0, due_at = ? "
                                   "WHERE id = ?"));
    if (!mastered)
        query.addBindValue(now + kRelearnDelay);
    query.addBindValue(id);
    return run(query, "标记掌握");
}

WordEntry WordStore::pick(qint64 now, bool force) const
{
    if (!mdb.isOpen())
        return {};

    // 到期内容：在最早到期的几条里随机取一条，避免每次顺序都一样
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("SELECT %1 FROM words WHERE mastered = 0 AND due_at <= ? "
                                 "AND last_shown_at <= ? ORDER BY due_at LIMIT 5")
                  .arg(QLatin1String(kColumns)));
    query.addBindValue(now);
    query.addBindValue(now - kRelearnDelay);
    QList<WordEntry> due;
    if (run(query, "挑选到期单词")) {
        while (query.next())
            due.append(readEntry(query));
    }
    if (!due.isEmpty())
        return due.at(QRandomGenerator::global()->bounded(static_cast<int>(due.size())));

    const WordEntry entry = selectOne(QStringLiteral("mastered = 0 AND last_shown_at <= ? "
                                                     "ORDER BY RANDOM() LIMIT 1"),
                                      { now - kRandomRepeatGap });
    if (entry.isValid() || !force)
        return entry;
    return selectOne(QStringLiteral("1 = 1 ORDER BY mastered, last_shown_at, RANDOM() LIMIT 1"),
                     {});
}

bool WordStore::markShown(qint64 id, qint64 now)
{
    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("UPDATE words SET last_shown_at = ? WHERE id = ?"));
    query.addBindValue(now);
    query.addBindValue(id);
    return run(query, "记录弹出时间");
}

bool WordStore::review(qint64 id, Grade grade, qint64 now)
{
    const WordEntry entry = get(id);
    if (!entry.isValid())
        return false;

    int stage = entry.stage;
    qint64 due = entry.dueAt;
    switch (grade) {
    case Forget:
        stage = 0;
        due = now + kRelearnDelay;
        break;
    case Fuzzy:
        due = now + kFuzzyDelay;
        break;
    case Know:
        // 还没到期就随机出现的条目，答对不推进阶段，否则一天内多答几次间隔就会过长
        if (entry.dueAt <= now) {
            due = now + kStageDays[qBound(0, stage, kStageCount - 1)] * kDay;
            stage = qMin(stage + 1, kStageCount);
        }
        break;
    }

    QSqlQuery query(mdb);
    query.prepare(QStringLiteral("UPDATE words SET stage = ?, due_at = ?, reviews = reviews + 1, "
                                 "mastered = ? WHERE id = ?"));
    query.addBindValue(stage);
    query.addBindValue(due);
    // 已掌握的内容没有答对时，重新加入复习
    query.addBindValue(entry.mastered && grade == Know ? 1 : 0);
    query.addBindValue(id);
    return run(query, "保存复习结果");
}
