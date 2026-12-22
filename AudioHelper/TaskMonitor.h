#ifndef TASKMONITOR_H
#define TASKMONITOR_H

/**
 * @file TaskMonitor.cpp
 * @author Asteri5m
 * @date 2025-02-08 0:47:22
 * @brief 系统任务监控器
 */

//win32 api
#include <Windows.h>
#include <Shlwapi.h>
#include <Psapi.h>
#include <Shlobj.h>

#include <QObject>
#include <QStandardItemModel>
#include <QFileIconProvider>
#include <QDir>
#include <QThread>
#include <QMutex>
#include "AudioCustom.h"
#include <QThreadPool>

typedef QList<TaskInfo> TaskInfoList;

inline QMutex taskMonitorMutex;

class TaskMonitor : public QObject
{
    Q_OBJECT
public:
    enum TaskMode {
        Process,
        Windows
    };
    Q_ENUM(TaskMode)

    enum FilterMode {
        All,
        Clear
    };
    Q_ENUM(FilterMode)

    explicit TaskMonitor(QObject *parent = nullptr);
    ~TaskMonitor();

    QStandardItemModel* getProcessModel();
    QStandardItemModel* getWindowsModel();
    QString filePath(const QModelIndex& index, TaskMode mode);
    void setFilter(QStringList& headers, TaskMode mode);
    void setFilter(FilterMode filterMode);

    static void getProcessList(TaskInfoList *taskInfoList);
    static void getWindowsList(TaskInfoList *taskInfoList);

    // ============ QML 后端接口 ============
    // 返回 "名称" 列表与 "路径" 列表（一一对应）
    Q_INVOKABLE QStringList processNames() const;
    Q_INVOKABLE QStringList processPaths() const;
    Q_INVOKABLE QStringList windowNames() const;
    Q_INVOKABLE QStringList windowPaths() const;
    // 刷新（异步枚举）
    Q_INVOKABLE void refresh();
    // 配置过滤规则（供 QML 读取偏好设置后调用）
    Q_INVOKABLE void configureFilters(bool filterSystem, bool filterDuplicate);

public slots:
    void update();

signals:
    // 数据枚举完成
    void updated();

private:
    void updateModel();
    void updateProcessModel();
    void updateWindowsModel();
    bool filterProcess(QString& text);
    bool filterWindows(QString& text);
    static QString getExeDescription(const QString &filePath);

    QStandardItemModel* mProcessModel;
    QStandardItemModel* mWindowsModel;
    QFileInfoList *mProcessInfoList;
    QFileInfoList *mWindowsInfoList;
    QStringList *mProcessNames;   // 与 mProcessInfoList 对应的名称
    QStringList *mWindowsNames;   // 与 mWindowsInfoList 对应的名称
    QStringList *mProcessFilter;
    QStringList *mWindowsFilter;
    FilterMode mFilterMode;
};

#endif // TASKMONITOR_H
