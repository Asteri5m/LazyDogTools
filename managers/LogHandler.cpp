/**
 * @file LogHandler.cpp
 * @author Asteri5m
 * @date 2025-02-07 18:09:32
 * @brief 程序日志，通过捕获QLog进行记录
 */

#include <QTextStream>
#include <QDebug>
#include <QDateTime>
#include <QMessageBox>
#include <algorithm>
#include "LogHandler.h"
#include "utils/Constants.h"

LogHandler::LogHandler()
    :mLogDir(DIR_LOG)
    ,mLogLevel(Undefined)
{
    // 仅打开日志文件，轮转延后到配置加载后执行（避免用默认模式误轮转）
    openLogFile();

    setvbuf(stdout, nullptr, _IONBF, 0);
}

LogHandler::~LogHandler()
{
    // 意外终止时输出缓冲区（不轮转，轮转由正常写日志流程控制）
    bool hasBuffered = false;
    {
        QMutexLocker locker(&mMutex);
        hasBuffered = !mLogBuffer.isEmpty();
    }
    if (hasBuffered) {
        setLogLevel(DebugLevel);
        clearBuffer();
    }
    mLogFile.close();
}

LogHandler& LogHandler::instance()
{
    static LogHandler instance;
    return instance;
}

void LogHandler::messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& msg)
{
    QString functionName = LogHandler::instance().extractFunctionName(QString::fromLatin1(context.function));

    if (LogHandler::instance().logLevel() == Undefined)
        LogHandler::instance().bufferLog(type, functionName, msg);

    if (!LogHandler::instance().enablePrint(type))
        return;

    LogHandler::instance().writeLog(type, functionName, msg);
}

void LogHandler::writeLog(QtMsgType type, const QString& tag, const QString& msg)
{
    QMutexLocker locker(&mMutex);

    // 仅日期轮转模式下跨天才触发轮转；大小轮转模式不按日期轮转
    if (mRotateMode == DateRotate && mLogDate != QDate::currentDate()) {
        rotateLogs();
    }

    if (mLogFile.isOpen()) {
        mLogFile.seek(mLogFile.size());
        QTextStream out(&mLogFile);
        QString levelText;

        switch (type) {
        case QtDebugMsg:
            levelText = "DEBUG";
            break;
        case QtInfoMsg:
            levelText = "INFO ";
            break;
        case QtWarningMsg:
            levelText = "WARN ";
            break;
        case QtCriticalMsg:
            levelText = "ERROR";
            break;
        case QtFatalMsg:
            levelText = "FATAL";
            QMessageBox::critical(nullptr, "程序崩溃", msg);
            break;
        }

        QString logMessage = QString("%1 [%2] - %3 - %4\n")
                                 .arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz"))
                                 .arg(levelText).arg(tag).arg(msg);

        // 输出到日志
        out << logMessage;
        out.flush();

        // 控制台输出
        fprintf(stdout, "%s", logMessage.toLocal8Bit().constData());
    }

    // 按文件大小轮转：写入后检查是否超过阈值
    if (mRotateMode == SizeRotate && mLogFile.isOpen()
        && mLogFile.size() >= static_cast<qint64>(mMaxSizeMB) * 1024 * 1024) {
        rotateLogs();
    }
}

void LogHandler::rotateLogs()
{
    mLogDate = QDate::currentDate();

    // 关闭当前日志文件
    if (mLogFile.isOpen()) {
        mLogFile.close();
    }

    // 在文件打开前轮转文件，否则无法轮转
    backupOldLogs();
    deleteOldLogs();

    openLogFile();
}

void LogHandler::openLogFile()
{
    mLogDate = QDate::currentDate();

    if (!mLogDir.exists()) {
        mLogDir.mkpath(".");
    }

    QString logFileName = mLogDir.filePath("log.txt");
    mLogFile.setFileName(logFileName);

    if (!mLogFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        qFatal() << "Failed to open log file:" << logFileName;
    }
}

void LogHandler::backupOldLogs()
{
    QString currentLogFileName = mLogDir.filePath("log.txt");

    if (!QFile::exists(currentLogFileName)) {
        return;
    }

    QFileInfo fileInfo(currentLogFileName);

    if (mRotateMode == DateRotate) {
        // 日期轮转：若日志仍是当天产生，则无需轮转（防御性判断）
        if (fileInfo.lastModified().date() == mLogDate) {
            return;
        }
    } else {
        // 大小轮转：未达阈值则无需轮转，继续追加写入
        if (fileInfo.size() < static_cast<qint64>(mMaxSizeMB) * 1024 * 1024) {
            return;
        }
    }

    // 生成不重复的备份文件名并重命名
    QString backupName = generateBackupName(fileInfo);
    QFile::rename(currentLogFileName, backupName);
}

// 生成不重复的轮转备份文件名
QString LogHandler::generateBackupName(const QFileInfo &fileInfo)
{
    QString base;
    if (mRotateMode == DateRotate) {
        // 日期轮转：用日志产生日期命名，每天一次
        base = QString("log_%1").arg(fileInfo.lastModified().date().toString("yyyyMMdd"));
    } else {
        // 大小轮转：同一天可能轮转多次，附加时分秒避免重名
        base = QString("log_%1").arg(fileInfo.lastModified().toString("yyyyMMdd_HHmmss"));
    }

    QString backupName = mLogDir.filePath(base + ".txt");
    // 极端情况下目标仍存在（同秒轮转），追加序号兜底，确保不重名
    int seq = 1;
    while (QFile::exists(backupName)) {
        backupName = mLogDir.filePath(QString("%1_%2.txt").arg(base).arg(seq++));
    }
    return backupName;
}

void LogHandler::deleteOldLogs()
{
    QStringList logFiles = mLogDir.entryList(QStringList() << "log_*.txt", QDir::Files);

    // 收集文件及修改时间
    QList<QPair<QDateTime, QString>> files;
    for (const QString &fileName : logFiles) {
        QFileInfo info(mLogDir.filePath(fileName));
        files.append(qMakePair(info.lastModified(), fileName));
    }

    // 按修改时间升序排序，最旧的在最前
    std::sort(files.begin(), files.end(), [](const QPair<QDateTime, QString> &a, const QPair<QDateTime, QString> &b) {
        return a.first < b.first;
    });

    // 只保留最近 mMaxBackupCount 个，删除更旧的
    int excess = files.size() - mMaxBackupCount;
    for (int i = 0; i < excess; ++i) {
        QFile::remove(mLogDir.filePath(files[i].second));
    }
}

QString LogHandler::extractFunctionName(const QString& functionSignature)
{
    static const QRegularExpression FuncNameRegex(R"(\b(?:__cdecl|__stdcall|__fastcall|__thiscall|__vectorcall)\s*(\w+::\w+))");
    QRegularExpressionMatch match = FuncNameRegex.match(functionSignature);
    if (match.hasMatch()) {
        return match.captured(1); // 提取函数名部分
    }
    return "LogHandler::Default";
}

void LogHandler::setLogLevel(LogLevel level)
{
    QMutexLocker locker(&mMutex);
    mLogLevel = level;
}

LogLevel LogHandler::logLevel() const
{
    QMutexLocker locker(&mMutex);
    return mLogLevel;
}

void LogHandler::setRotateMode(RotateMode mode)
{
    QMutexLocker locker(&mMutex);
    mRotateMode = mode;
}

RotateMode LogHandler::rotateMode() const
{
    QMutexLocker locker(&mMutex);
    return mRotateMode;
}

void LogHandler::setMaxSizeMB(int mb)
{
    QMutexLocker locker(&mMutex);
    mMaxSizeMB = qBound(1, mb, 10);
}

int LogHandler::maxSizeMB() const
{
    QMutexLocker locker(&mMutex);
    return mMaxSizeMB;
}

void LogHandler::setMaxBackupCount(int count)
{
    QMutexLocker locker(&mMutex);
    mMaxBackupCount = qBound(1, count, 100);
}

int LogHandler::maxBackupCount() const
{
    QMutexLocker locker(&mMutex);
    return mMaxBackupCount;
}

LogLevel LogHandler::logLevelFromString(const QString &str)
{
    if (str == "调试")    return DebugLevel;
    if (str == "信息")    return InfoLevel;
    if (str == "警告")    return WarningLevel;
    if (str == "错误")    return CriticalLevel;
    if (str == "致命")    return FatalLevel;
    return InfoLevel;  // 默认信息
}

QString LogHandler::logLevelToString(LogLevel level)
{
    switch (level) {
    case DebugLevel:    return "调试";
    case InfoLevel:     return "信息";
    case WarningLevel:  return "警告";
    case CriticalLevel: return "错误";
    case FatalLevel:    return "致命";
    default:            return "信息";
    }
}

void LogHandler::bufferLog(QtMsgType type, const QString& tag, const QString& msg)
{
    // 将日志信息存储在缓冲区中
    QMutexLocker locker(&mMutex);
    mLogBuffer.append({ type, tag, msg });
}

void LogHandler::clearBuffer()
{
    LogBuffer pending;
    {
        QMutexLocker locker(&mMutex);
        pending = mLogBuffer;
        mLogBuffer.clear();
    }

    // 输出缓冲区中的日志
    for (const auto &logEntry : pending) {
        if (enablePrint(logEntry.type)) {
            writeLog(logEntry.type, logEntry.tag, logEntry.msg);
        }
    }
}

bool LogHandler::enablePrint(QtMsgType type)
{
    LogLevel logLevel;

    switch (type) {
    case QtDebugMsg:
        logLevel = DebugLevel;
        break;
    case QtInfoMsg:
        logLevel = InfoLevel;
        break;
    case QtWarningMsg:
        logLevel = WarningLevel;
        break;
    case QtCriticalMsg:
        logLevel = CriticalLevel;
        break;
    case QtFatalMsg:
        logLevel = FatalLevel;
        break;
    }

    // 返回是否可以输出日志
    return logLevel >= LogHandler::instance().logLevel();
}

LONG WINAPI LogHandler::UnhandledExceptionFilter(EXCEPTION_POINTERS *exceptionInfo) {
    // 获取异常信息
    PEXCEPTION_RECORD exceptionRecord = exceptionInfo->ExceptionRecord;

    // 输出异常代码和地址
    DWORD exceptionCode = exceptionRecord->ExceptionCode;
    PVOID exceptionAddress = exceptionRecord->ExceptionAddress;

    // 信息输出到日志
    qCritical() << "Unhandled Exception occurred!";
    qCritical() << "Exception Code:" << QString::number(exceptionCode, 16);
    qCritical() << "Exception Address:" << QString::number(reinterpret_cast<quintptr>(exceptionAddress), 16);

    // 获取线程和进程信息
    HANDLE process = GetCurrentProcess();
    HANDLE thread = GetCurrentThread();
    DWORD threadId = GetThreadId(thread);
    DWORD processId = GetProcessId(process);

    qDebug() << "Thread ID:" << threadId;
    qDebug() << "Process ID:" << processId;

    // 堆栈信息
    SymInitialize(process, NULL, TRUE);
    SymSetOptions(SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);

    STACKFRAME64 stackFrame = {0};
    CONTEXT* context = exceptionInfo->ContextRecord;
    stackFrame.AddrPC.Offset = context->Rip;
    stackFrame.AddrPC.Mode = AddrModeFlat;
    stackFrame.AddrStack.Offset = context->Rsp;
    stackFrame.AddrStack.Mode = AddrModeFlat;
    stackFrame.AddrFrame.Offset = context->Rbp;
    stackFrame.AddrFrame.Mode = AddrModeFlat;

    while (StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, thread, &stackFrame, context, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL)) {
        if (stackFrame.AddrPC.Offset == 0)
            break;

        char symbolBuffer[sizeof(SYMBOL_INFO) + 256] = {0};
        PSYMBOL_INFO symbol = (PSYMBOL_INFO)symbolBuffer;
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = 255;

        if (SymFromAddr(process, stackFrame.AddrPC.Offset, 0, symbol)) {
            qDebug() <<  QString("0x%1: %2").arg(symbol->Address, 0, 16).arg(symbol->Name);
        }
    }

    QString message = QString("程序发生了意外错误，程序将关闭。<br><br>"
                              "异常代码: 0x%1<br>"
                              "异常地址: %2")
                          .arg(QString::number(exceptionCode, 16))
                          .arg(reinterpret_cast<quintptr>(exceptionAddress), 0, 16);
    qFatal() << message.toUtf8().constData();

    return EXCEPTION_EXECUTE_HANDLER;
}
