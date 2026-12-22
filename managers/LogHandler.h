#ifndef LOGHANDLER_H
#define LOGHANDLER_H

/**
 * @file LogHandler.h
 * @author Asteri5m
 * @date 2025-02-07 18:09:32
 * @brief 程序日志，通过捕获QLog进行记录
 */

#include <QFile>
#include <QDate>
#include <QMutex>
#include <QMutexLocker>
#include <QDir>
#include <QRegularExpression>
#include <Windows.h>
#include <DbgHelp.h>


enum LogLevel {
    DebugLevel,
    InfoLevel,
    WarningLevel,
    CriticalLevel,
    FatalLevel,
    Undefined,
};

// 日志轮转方式
enum RotateMode {
    DateRotate,  // 按日期轮转
    SizeRotate,  // 按文件大小轮转
};


class LogHandler
{
public:
    static LogHandler &instance();
    static void messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& msg);
    static LONG UnhandledExceptionFilter(EXCEPTION_POINTERS *exceptionInfo);

    void writeLog(QtMsgType type, const QString& tag, const QString& msg);
    void rotateLogs();
    void setLogLevel(LogLevel level);
    LogLevel logLevel() const;
    void clearBuffer();

    // 日志轮转配置
    void setRotateMode(RotateMode mode);
    RotateMode rotateMode() const;
    void setMaxSizeMB(int mb);
    int maxSizeMB() const;
    void setMaxBackupCount(int count);
    int maxBackupCount() const;

    // 日志等级字符串转换
    static LogLevel logLevelFromString(const QString &str);
    static QString logLevelToString(LogLevel level);

private:
    LogHandler();
    ~LogHandler();

    struct LogEntry {
        QtMsgType type;
        QString tag;
        QString msg;
    };

    typedef QVector<LogEntry> LogBuffer;


    bool enablePrint(QtMsgType type);
    void openLogFile();  // 仅打开日志文件（不轮转）
    void backupOldLogs();
    void deleteOldLogs();
    QString generateBackupName(const QFileInfo &fileInfo);
    QString extractFunctionName(const QString &functionSignature);
    void bufferLog(QtMsgType type, const QString &tag, const QString &msg);

    QDir mLogDir;
    QFile mLogFile;
    mutable QMutex mMutex;
    QDate mLogDate;
    LogLevel mLogLevel;
    LogBuffer mLogBuffer;

    RotateMode mRotateMode = DateRotate;
    int mMaxSizeMB = 5;         // 大小轮转阈值（MB）
    int mMaxBackupCount = 30;   // 最多保留的轮转文件数量
};

#endif // LOGHANDLER_H
