#ifndef WORDSTORE_H
#define WORDSTORE_H

/**
 * @file WordStore.h
 * @brief 单词助手数据层：单词本、复习进度与配置的本地存储
 *
 * 所有与时间相关的接口都由调用方传入当前时间（Unix 秒），便于独立验证调度逻辑。
 */

#include <QJsonObject>
#include <QList>
#include <QSqlDatabase>
#include <QString>

struct WordEntry {
    qint64 id = 0;
    QString kind;           // word / sentence
    QString text;           // 单词（短语）或句子原文
    QJsonObject data;       // 大模型生成的完整学习内容
    qint64 createdAt = 0;
    qint64 dueAt = 0;       // 下次应复习时间
    qint64 lastShownAt = 0; // 上次弹出时间
    int stage = 0;          // 记忆阶段，越大间隔越长
    int reviews = 0;
    bool mastered = false;

    bool isValid() const { return id > 0; }
};

class WordStore
{
public:
    enum Grade { Forget, Fuzzy, Know };
    enum Filter { All, Learning, Mastered };

    WordStore() = default;
    ~WordStore();
    WordStore(const WordStore &) = delete;
    WordStore &operator=(const WordStore &) = delete;

    bool open(const QString &filePath, const QString &connectionName);

    QString config(const QString &key, const QString &fallback = QString()) const;
    bool setConfig(const QString &key, const QString &value);

    // 新增或更新内容；已存在时只更新学习内容，保留复习进度。返回条目 id，失败为 0
    qint64 upsert(const QString &kind, const QString &text, const QJsonObject &data, qint64 now);
    WordEntry find(const QString &kind, const QString &text) const;
    WordEntry get(qint64 id) const;
    QList<WordEntry> list(const QString &search, Filter filter) const;
    int count() const;
    bool remove(qint64 id);
    bool setMastered(qint64 id, bool mastered, qint64 now);

    // 挑选要弹出的条目：到期的优先，其次随机抽取一段时间内没出现过的。
    // force 为 true 时（用户手动触发）忽略时间限制，尽量返回一条
    WordEntry pick(qint64 now, bool force) const;
    bool markShown(qint64 id, qint64 now);
    // 记录复习反馈并安排下次时间
    bool review(qint64 id, Grade grade, qint64 now);

private:
    QSqlDatabase mdb;
    QString mConnectionName;

    WordEntry selectOne(const QString &where, const QVariantList &binds) const;
};

#endif // WORDSTORE_H
