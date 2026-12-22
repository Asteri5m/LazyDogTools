#ifndef AUDIOCUSTOM_H
#define AUDIOCUSTOM_H

/**
 * @file AudioCustom.h
 * @author Asteri5m
 * @date 2025-02-08 0:20:14
 * @brief AudioHelper 的数据结构定义（自绘组件已迁移至 QML，此处仅保留数据）
 */

#include <QString>
#include <QList>
#include <QMap>

#define TAG_DEFAULT_WIDTH 120

struct TaskInfo {
    QString name;
    QString path;
    qint64 survivalTime;
};

struct AudioDeviceInfo {
    QString name;
    QString id;
};

struct TypeInfo
{
    QString type;
    QString tag;
};

struct RelatedItem {
    uint id;            // 数据库id
    TaskInfo taskInfo;
    TypeInfo typeInfo;
    AudioDeviceInfo audioDeviceInfo;
};

typedef QList<RelatedItem> RelatedList;

#endif // AUDIOCUSTOM_H
