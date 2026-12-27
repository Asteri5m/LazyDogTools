/**
 * @file BatteryProtocols.cpp
 * @brief 电量助手协议适配层实现
 *
 * 包含内置专用协议（标准 HID / Razer / SinoWealth / 2.4G 接收器）与
 * 通用协议族（由 BatteryProtocolData.cpp 提供数据）的执行器。
 */

#include "BatteryProtocols.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <tlhelp32.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QPair>
#include <QSet>
#include <QStringList>
#include <QtGlobal>
#include <utility>

#include <setupapi.h>
#include <cfgmgr32.h>
#include <devpropdef.h>

namespace BatteryProtocols {

bool containsAny(const QString &text, const QStringList &keywords);
QString hex16(quint16 value);

HANDLE openHidIo(const QString &path)
{
    static const DWORD accessModes[] = {
        GENERIC_READ | GENERIC_WRITE, GENERIC_WRITE, GENERIC_READ, 0
    };
    const LPCWSTR nativePath = reinterpret_cast<LPCWSTR>(path.utf16());
    for (DWORD access : accessModes) {
        HANDLE h = CreateFileW(nativePath, access, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE)
            return h;
    }
    return INVALID_HANDLE_VALUE;
}

int percentFromField(ULONG value, LONG low, LONG high)
{
    if (low >= 0 && high > low && value >= static_cast<ULONG>(low)
            && value <= static_cast<ULONG>(high)) {
        return qRound((static_cast<double>(value) - low) * 100.0 / (high - low));
    }
    if (value <= 100)
        return static_cast<int>(value);
    return -1;
}

struct BatteryField {
    quint8 reportId = 0;
    quint16 usagePage = 0;
    quint16 usage = 0;
    quint16 link = 0;
    LONG logicalMin = 0;
    LONG logicalMax = 0;
};

// 读取 HID 描述符声明的标准电池字段（0x06/0x20 或 0x85/0x64），按逻辑范围换算百分比
int readStandardHidBattery(const QString &path, PHIDP_PREPARSED_DATA pp, const HIDP_CAPS &caps)
{
    if (caps.FeatureReportByteLength < 2 || caps.NumberFeatureValueCaps == 0)
        return -1;

    QVector<BatteryField> fields;
    USHORT count = caps.NumberFeatureValueCaps;
    QVector<HIDP_VALUE_CAPS> valueCaps(count);
    USHORT actual = count;
    if (HidP_GetValueCaps(HidP_Feature, valueCaps.data(), &actual, pp) != HIDP_STATUS_SUCCESS)
        return -1;

    for (USHORT i = 0; i < actual; ++i) {
        const HIDP_VALUE_CAPS &vc = valueCaps.at(i);
        quint16 usage = 0;
        if (vc.UsagePage == 0x06) {
            const bool match = vc.IsRange
                    ? (vc.Range.UsageMin <= 0x20 && vc.Range.UsageMax >= 0x20)
                    : (vc.NotRange.Usage == 0x20);
            if (match)
                usage = 0x20;
        } else if (vc.UsagePage == 0x85) {
            const bool match = vc.IsRange
                    ? (vc.Range.UsageMin <= 0x64 && vc.Range.UsageMax >= 0x64)
                    : (vc.NotRange.Usage == 0x64);
            if (match)
                usage = 0x64;
        }
        if (usage == 0)
            continue;
        BatteryField field;
        field.reportId = static_cast<quint8>(vc.ReportID);
        field.usagePage = vc.UsagePage;
        field.usage = usage;
        field.link = vc.LinkCollection;
        field.logicalMin = vc.LogicalMin;
        field.logicalMax = vc.LogicalMax;
        fields.append(field);
    }
    if (fields.isEmpty())
        return -1;

    HANDLE h = openHidIo(path);
    if (h == INVALID_HANDLE_VALUE) {
        batteryDiagEvent(QStringLiteral("standard-hid"), QStringLiteral("open"), false, -1,
                  QStringLiteral("CreateFile failed"));
        return -1;
    }

    QVector<quint8> reportIds;
    for (const BatteryField &field : fields) {
        if (!reportIds.contains(field.reportId))
            reportIds.append(field.reportId);
    }
    if (reportIds.isEmpty())
        reportIds.append(0);

    int result = -1;
    for (quint8 reportId : reportIds) {
        QByteArray report(caps.FeatureReportByteLength, '\0');
        report[0] = static_cast<char>(reportId);
        const QByteArray request(1, static_cast<char>(reportId));
        if (!HidD_GetFeature(h, report.data(), static_cast<ULONG>(report.size()))) {
            batteryDiagEvent(QStringLiteral("standard-hid"), QStringLiteral("getFeature"), false, -1,
                      QStringLiteral("reportId=%1 GetFeature failed").arg(reportId),
                      request);
            continue;
        }
        bool found = false;
        for (const BatteryField &field : fields) {
            if (field.reportId != reportId)
                continue;
            ULONG value = 0;
            if (HidP_GetUsageValue(HidP_Feature, field.usagePage, field.link,
                                   field.usage, &value, pp,
                                   reinterpret_cast<PCHAR>(report.data()),
                                   static_cast<ULONG>(report.size())) != HIDP_STATUS_SUCCESS)
                continue;
            const int level = percentFromField(value, field.logicalMin, field.logicalMax);
            if (level >= 0) {
                batteryDiagEvent(QStringLiteral("standard-hid"), QStringLiteral("getFeature"), true, level,
                          QStringLiteral("reportId=%1 usagePage=%2 usage=%3 value=%4 range=%5..%6")
                          .arg(reportId).arg(hex16(field.usagePage)).arg(hex16(field.usage))
                          .arg(value).arg(field.logicalMin).arg(field.logicalMax),
                          request, report);
                result = level;
                found = true;
                break;
            }
        }
        if (!found) {
            batteryDiagEvent(QStringLiteral("standard-hid"), QStringLiteral("getFeature"), false, -1,
                      QStringLiteral("reportId=%1 no valid battery value").arg(reportId),
                      request, report);
        }
        if (result >= 0)
            break;
    }

    CloseHandle(h);
    return result;
}

// ============ Razer 90 字节 Feature 协议（只读电量查询） ============

// OpenRazer 无线型号表：PID -> 事务 ID
const QHash<quint16, quint8> &razerKnownMap()
{
    static const QHash<quint16, quint8> map = {
        // 耳机
        { 0x0528, 0x3F }, { 0x0555, 0x3F }, { 0x0556, 0x3F }, { 0x0557, 0x3F },
        // 鼠标充电底座
        { 0x00A4, 0x1F },
        // 无线键盘
        { 0x0290, 0x9F }, { 0x0292, 0x1F }, { 0x0296, 0x9F }, { 0x0298, 0x1F },
        { 0x0271, 0x9F }, { 0x0258, 0x1F }, { 0x02BA, 0x9F }, { 0x02B9, 0x1F },
        { 0x02D5, 0x9F }, { 0x02D7, 0x1F }, { 0x02F5, 0x9F },
        { 0x025A, 0x3F }, { 0x025C, 0x9F },
        // 无线鼠标
        { 0x001F, 0xFF }, { 0x0024, 0xFF }, { 0x0025, 0xFF }, { 0x0032, 0xFF },
        { 0x003E, 0xFF }, { 0x003F, 0xFF }, { 0x0044, 0xFF }, { 0x0045, 0xFF },
        { 0x0059, 0x3F }, { 0x005A, 0x3F }, { 0x0062, 0x1F }, { 0x006F, 0x1F },
        { 0x0070, 0x1F }, { 0x0072, 0x3F }, { 0x0073, 0x3F }, { 0x0077, 0x1F },
        { 0x0080, 0x1F }, { 0x007A, 0xFF }, { 0x007B, 0xFF }, { 0x007C, 0x3F },
        { 0x007D, 0x3F }, { 0x0083, 0xFF }, { 0x0086, 0x1F }, { 0x0088, 0x1F },
        { 0x008F, 0x1F }, { 0x0090, 0x1F }, { 0x0094, 0x1F }, { 0x009A, 0x1F },
        { 0x009C, 0x1F }, { 0x009E, 0x1F }, { 0x009F, 0x1F }, { 0x00A5, 0x1F },
        { 0x00A6, 0x1F }, { 0x00A7, 0x1F }, { 0x00A8, 0x1F }, { 0x00AA, 0x1F },
        { 0x00AB, 0x1F }, { 0x00AF, 0x1F }, { 0x00B0, 0x1F }, { 0x00B3, 0x1F },
        { 0x00B4, 0x1F }, { 0x00B6, 0x1F }, { 0x00B7, 0x1F }, { 0x00B8, 0x1F },
        { 0x00B9, 0x1F }, { 0x00BE, 0x1F }, { 0x00BF, 0x1F }, { 0x00F0, 0x1F },
        { 0x00C0, 0x1F }, { 0x00C1, 0x1F }, { 0x00C2, 0x1F }, { 0x00C3, 0x1F },
        { 0x00C4, 0x1F }, { 0x00C5, 0x1F }, { 0x00C7, 0x1F }, { 0x00C8, 0x1F },
        { 0x00CC, 0x1F }, { 0x00CD, 0x1F }, { 0x00D0, 0x1F }, { 0x00D1, 0x1F },
        { 0x00D3, 0x1F }, { 0x00D4, 0x1F }, { 0x00D6, 0x1F }, { 0x00D7, 0x1F },
        { 0x00DA, 0x1F }, { 0x00DB, 0x1F },
        { 0x00E2, 0x1F }, { 0x00E3, 0x1F }, { 0x00E5, 0x1F }, { 0x00E6, 0x1F },
        { 0x00DE, 0x1F }, { 0x00DF, 0x1F }
    };
    return map;
}

int razerTransactionId(quint16 pid, const QString &productName)
{
    const QHash<quint16, quint8> &known = razerKnownMap();
    const auto it = known.constFind(pid);
    if (it != known.constEnd())
        return it.value();

    static const QStringList wirelessWords = {
        QStringLiteral("hyperspeed"), QStringLiteral("wireless"), QStringLiteral("receiver"),
        QStringLiteral("dongle"), QStringLiteral("dock"), QStringLiteral("blackshark"),
        QStringLiteral("barracuda"), QStringLiteral("nari")
    };
    if (containsAny(productName.toLower(), wirelessWords))
        return 0x1F;
    return -1;
}

QByteArray buildRazerRequest(quint8 tid, quint8 cmdClass, quint8 cmdId)
{
    QByteArray message(90, '\0');
    message[1] = static_cast<char>(tid);
    message[5] = static_cast<char>(0x02);
    message[6] = static_cast<char>(cmdClass);
    message[7] = static_cast<char>(cmdId);
    quint8 crc = 0;
    for (int i = 2; i < 88; ++i)
        crc ^= static_cast<quint8>(message.at(i));
    message[88] = static_cast<char>(crc);
    return message;
}

bool razerCrcOk(const QByteArray &data)
{
    if (data.size() < 90)
        return false;
    quint8 crc = 0;
    for (int i = 2; i < 88; ++i)
        crc ^= static_cast<quint8>(data.at(i));
    return crc == static_cast<quint8>(data.at(88));
}

int readRazerBattery(const QString &path, quint8 tid, quint16 productId)
{
    HANDLE h = openHidIo(path);
    if (h == INVALID_HANDLE_VALUE) {
        batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("open"), false, -1,
                  QStringLiteral("CreateFile failed"));
        return -1;
    }

    QByteArray packet(1, '\0');
    packet.append(buildRazerRequest(tid, 0x07, 0x80));

    auto sendRequest = [&h, &packet, tid]() -> bool {
        const bool ok = HidD_SetFeature(h, packet.data(), static_cast<ULONG>(packet.size())) != FALSE;
        batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("setFeature"), ok, ok ? 0 : -1,
                  QStringLiteral("tid=0x%1 cmd=0x07:0x80")
                  .arg(tid, 2, 16, QLatin1Char('0')),
                  packet);
        return ok;
    };

    int battery = -1;
    int responseLogged = 0;
    if (sendRequest()) {
        int sends = 1;
        int foreign = 0;
        Sleep(60);
        const ULONGLONG deadline = GetTickCount64() + 1000;
        while (GetTickCount64() < deadline) {
            QByteArray report(91, '\0');
            if (!HidD_GetFeature(h, report.data(), static_cast<ULONG>(report.size())))
                break;
            const QByteArray data = report.mid(1, 90);
            if (data.size() < 90)
                break;
            const quint8 status = static_cast<quint8>(data.at(0));
            const quint8 cmdClass = static_cast<quint8>(data.at(6));
            const quint8 cmdId = static_cast<quint8>(data.at(7));
            const quint8 replyTid = static_cast<quint8>(data.at(1));
            const bool crcOk = razerCrcOk(data);

            if (cmdClass == 0x07 && cmdId == 0x80 && status == 0x02) {
                if (replyTid == tid && crcOk) {
                    const int raw = static_cast<quint8>(data.at(9));
                    const bool floorScale = productId == 0x00BE || productId == 0x00BF
                            || productId == 0x00E5 || productId == 0x00E6
                            || productId == 0x00F0;
                    battery = qBound(0, floorScale ? raw * 100 / 255
                                                   : qRound(raw * 100.0 / 255.0), 100);
                    batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("getFeature"), true, battery,
                              QStringLiteral("status=0x%1 tid=0x%2 crc=%3 raw=%4 sends=%5 foreign=%6")
                              .arg(status, 2, 16, QLatin1Char('0'))
                              .arg(replyTid, 2, 16, QLatin1Char('0'))
                              .arg(crcOk ? QStringLiteral("ok") : QStringLiteral("bad"))
                              .arg(raw).arg(sends).arg(foreign),
                              QByteArray(), data);
                    break;
                }
                ++foreign;
            } else if (cmdClass != 0x07 || cmdId != 0x80) {
                // 其他程序（如 Synapse）的报文，稍后重发本查询
                ++foreign;
            } else if (status == 0x01) {
                Sleep(80);
                continue;
            } else if (status == 0x04 || status == 0x05) {
                if (responseLogged < 2) {
                    batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("getFeature"), false, -1,
                              QStringLiteral("status=0x%1 cmd=0x%2:0x%3 tid=0x%4 crc=%5")
                              .arg(status, 2, 16, QLatin1Char('0'))
                              .arg(cmdClass, 2, 16, QLatin1Char('0'))
                              .arg(cmdId, 2, 16, QLatin1Char('0'))
                              .arg(replyTid, 2, 16, QLatin1Char('0'))
                              .arg(crcOk ? QStringLiteral("ok") : QStringLiteral("bad")),
                              QByteArray(), data);
                    ++responseLogged;
                }
                break;
            } else {
                if (responseLogged < 2) {
                    batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("getFeature"), false, -1,
                              QStringLiteral("status=0x%1 cmd=0x%2:0x%3 tid=0x%4 crc=%5")
                              .arg(status, 2, 16, QLatin1Char('0'))
                              .arg(cmdClass, 2, 16, QLatin1Char('0'))
                              .arg(cmdId, 2, 16, QLatin1Char('0'))
                              .arg(replyTid, 2, 16, QLatin1Char('0'))
                              .arg(crcOk ? QStringLiteral("ok") : QStringLiteral("bad")),
                              QByteArray(), data);
                    ++responseLogged;
                }
                break;
            }

            if (foreign > 0) {
                if (foreign % 4 == 0 && sends < 3 && sendRequest()) {
                    ++sends;
                    Sleep(60);
                } else {
                    Sleep(40);
                }
            }
        }
    }

    batteryDiagEvent(QStringLiteral("razer"), QStringLiteral("result"), battery >= 0, battery,
              QStringLiteral("tid=0x%1").arg(tid, 2, 16, QLatin1Char('0')));
    CloseHandle(h);
    return battery;
}

// ============ SinoWealth 520 字节 Feature 电量查询（有线键盘） ============

bool isSinoWealthBatteryTarget(quint16 vid, quint16 pid)
{
    // MCHOSE G87 / G75 V2 有线模式的 520 字节 Feature 通道。
    // RK R87 Pro（258A:019F）有线模式写该通道会导致键盘灯效闪灭一次，不在此列。
    return (vid == 0x41E4 && pid == 0x2201)
            || (vid == 0x3837 && pid == 0x3016);
}

int readSinoWealthBattery(const QString &path)
{
    HANDLE h = openHidIo(path);
    if (h == INVALID_HANDLE_VALUE) {
        batteryDiagEvent(QStringLiteral("sinowealth"), QStringLiteral("open"), false, -1,
                  QStringLiteral("CreateFile failed"));
        return -1;
    }

    QByteArray request(520, '\0');
    request[0] = static_cast<char>(0x06);
    request[1] = static_cast<char>(0x87);
    request[4] = static_cast<char>(0x01);
    request[6] = static_cast<char>(0x02);

    int battery = -1;
    const bool sent = HidD_SetFeature(h, request.data(), static_cast<ULONG>(request.size())) != FALSE;
    batteryDiagEvent(QStringLiteral("sinowealth"), QStringLiteral("setFeature"), sent, sent ? 0 : -1,
              QStringLiteral("cmd=0x06:0x87 len=520"), request);
    if (sent) {
        for (int attempt = 0; attempt < 4 && battery < 0; ++attempt) {
            Sleep(attempt == 0 ? 50 : 30);
            QByteArray response(520, '\0');
            response[0] = static_cast<char>(0x06);
            if (!HidD_GetFeature(h, response.data(), static_cast<ULONG>(response.size()))) {
                batteryDiagEvent(QStringLiteral("sinowealth"), QStringLiteral("getFeature"), false, -1,
                          QStringLiteral("attempt=%1 GetFeature failed").arg(attempt + 1));
                break;
            }
            const quint8 command = static_cast<quint8>(response.at(1));
            const int level = static_cast<quint8>(response.at(8));
            batteryDiagEvent(QStringLiteral("sinowealth"), QStringLiteral("getFeature"),
                      command == 0x87 && level >= 1 && level <= 100,
                      command == 0x87 && level >= 1 && level <= 100 ? level : -1,
                      QStringLiteral("attempt=%1 command=0x%2 level=%3")
                      .arg(attempt + 1)
                      .arg(command, 2, 16, QLatin1Char('0'))
                      .arg(level),
                      QByteArray(), response);
            if (command == 0x87 && level >= 1 && level <= 100)
                battery = level;
        }
    }

    batteryDiagEvent(QStringLiteral("sinowealth"), QStringLiteral("result"), battery >= 0, battery);
    CloseHandle(h);
    return battery;
}

// ============ 2.4G 键盘接收器（3554:FA09）0x13/0x4A 只读电量查询 ============

HANDLE openHidTransport(const QString &path)
{
    return CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                       GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
}

bool hidWriteReport(HANDLE h, const QByteArray &data, int timeoutMs)
{
    OVERLAPPED ov;
    ZeroMemory(&ov, sizeof(ov));
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent)
        return false;

    DWORD written = 0;
    BOOL ok = WriteFile(h, data.constData(), static_cast<DWORD>(data.size()), &written, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, static_cast<DWORD>(timeoutMs)) == WAIT_OBJECT_0)
            ok = GetOverlappedResult(h, &ov, &written, FALSE);
        else {
            CancelIoEx(h, &ov);
            GetOverlappedResult(h, &ov, &written, TRUE);
        }
    }
    CloseHandle(ov.hEvent);
    return ok && written == static_cast<DWORD>(data.size());
}

QByteArray hidReadReport(HANDLE h, int size, int timeoutMs)
{
    QByteArray buffer(size, '\0');
    OVERLAPPED ov;
    ZeroMemory(&ov, sizeof(ov));
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent)
        return QByteArray();

    DWORD bytesRead = 0;
    BOOL ok = ReadFile(h, buffer.data(), static_cast<DWORD>(size), &bytesRead, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, static_cast<DWORD>(timeoutMs)) == WAIT_OBJECT_0)
            ok = GetOverlappedResult(h, &ov, &bytesRead, FALSE);
        else {
            CancelIoEx(h, &ov);
            GetOverlappedResult(h, &ov, &bytesRead, TRUE);
        }
    }
    CloseHandle(ov.hEvent);
    if (ok && bytesRead > 0) {
        buffer.resize(static_cast<int>(bytesRead));
        return buffer;
    }
    return QByteArray();
}

QByteArray buildReceiverRequest(quint8 command, quint8 tail)
{
    QByteArray frame(20, '\0');
    frame[0] = static_cast<char>(0x13);
    frame[1] = static_cast<char>(command);
    frame[2] = static_cast<char>(0x01);
    frame[19] = static_cast<char>(tail);
    return frame;
}

bool receiverExchange(HANDLE h, const QByteArray &request, quint8 expectedCommand,
                      int timeoutMs, QByteArray *reply)
{
    if (!hidWriteReport(h, request, 500)) {
        batteryDiagEvent(QStringLiteral("receiver"), QStringLiteral("write"), false, -1,
                  QStringLiteral("cmd=0x%1 write failed").arg(expectedCommand, 2, 16, QLatin1Char('0')),
                  request);
        return false;
    }

    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeoutMs);
    while (GetTickCount64() < deadline) {
        const int remaining = static_cast<int>(deadline - GetTickCount64());
        if (remaining <= 0)
            break;
        QByteArray received = hidReadReport(h, 20, remaining);
        if (received.isEmpty())
            break;
        if (received.size() == 20
                && static_cast<quint8>(received.at(0)) == 0x13
                && static_cast<quint8>(received.at(1)) == expectedCommand
                && static_cast<quint8>(received.at(2)) == 0x01
                && static_cast<quint8>(received.at(3)) == 0x00
                && received != request) {
            if (reply)
                *reply = received;
            batteryDiagEvent(QStringLiteral("receiver"), QStringLiteral("read"), true, 0,
                      QStringLiteral("cmd=0x%1 matched reply").arg(expectedCommand, 2, 16, QLatin1Char('0')),
                      request, received);
            return true;
        }
    }
    batteryDiagEvent(QStringLiteral("receiver"), QStringLiteral("read"), false, -1,
              QStringLiteral("cmd=0x%1 timeout/no matching reply").arg(expectedCommand, 2, 16, QLatin1Char('0')),
              request);
    return false;
}

int readReceiverBattery(const QString &path)
{
    HANDLE h = openHidTransport(path);
    if (h == INVALID_HANDLE_VALUE) {
        batteryDiagEvent(QStringLiteral("receiver"), QStringLiteral("open"), false, -1,
                  QStringLiteral("CreateFile with GENERIC_READ|GENERIC_WRITE failed"));
        return -1;
    }

    int battery = -1;
    QByteArray reply;
    const QByteArray identity = buildReceiverRequest(0x05, 0x19);
    if (receiverExchange(h, identity, 0x05, 800, &reply)) {
        const QByteArray request = buildReceiverRequest(0x4A, 0x5E);
        if (receiverExchange(h, request, 0x4A, 1800, &reply) && reply.size() == 20) {
            const int level = static_cast<quint8>(reply.at(5));
            if (level >= 1 && level <= 100)
                battery = level;
        }
    }

    batteryDiagEvent(QStringLiteral("receiver"), QStringLiteral("result"), battery >= 0, battery);
    CloseHandle(h);
    return battery;
}



QByteArray parseHexBytes(const QString &text)
{
    QString hex = text;
    hex.remove(QLatin1Char(' '));
    hex.remove(QLatin1Char('\t'));
    hex.remove(QLatin1Char('\n'));
    hex.remove(QLatin1Char('\r'));
    return QByteArray::fromHex(hex.toLatin1());
}

bool containsAny(const QString &text, const QStringList &keywords)
{
    for (const QString &keyword : keywords) {
        if (text.contains(keyword))
            return true;
    }
    return false;
}

QString hex16(quint16 value)
{
    return QStringLiteral("0x%1").arg(value, 4, 16, QLatin1Char('0')).toUpper();
}

// ============ Logitech HID++ 2.0 无线接收器/直连设备电量查询 ============

namespace {

const DEVPROPKEY kHidppPkeyContainerId = {
    { 0x8c7ed206, 0x3f8a, 0x4827, { 0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c } }, 2
};

bool hidppIsValidContainer(const GUID &guid)
{
    if (guid.Data1 != 0 || guid.Data2 != 0 || guid.Data3 != 0)
        return true;
    bool allZero = true;
    bool allFF = true;
    for (BYTE b : guid.Data4) {
        if (b != 0x00)
            allZero = false;
        if (b != 0xFF)
            allFF = false;
    }
    return !allZero && !allFF;
}

QString hidppContainerId(const QString &path)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    const LPCWSTR iface = reinterpret_cast<LPCWSTR>(path.utf16());
    CONFIGRET cr = CM_Get_Device_Interface_PropertyW(iface, &kHidppPkeyContainerId,
                                                     &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return QString();
    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_Device_Interface_PropertyW(iface, &kHidppPkeyContainerId, &propType,
                                           reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS)
        return QString();
    if (propType == DEVPROP_TYPE_GUID && bufferSize >= sizeof(GUID)) {
        const GUID guid = *reinterpret_cast<const GUID *>(buffer.constData());
        if (!hidppIsValidContainer(guid))
            return QString();
        const QByteArray bytes = QByteArray::fromRawData(reinterpret_cast<const char *>(&guid),
                                                         sizeof(GUID));
        return QString::fromLatin1(bytes.toHex());
    }
    if (propType == DEVPROP_TYPE_STRING)
        return QString::fromWCharArray(reinterpret_cast<LPCWSTR>(buffer.constData())).trimmed();
    return QString();
}

QString findHidppSiblingPath(const QString &longPath, quint16 vendorId, quint16 productId,
                             quint16 targetPage, quint16 targetUsage,
                             int targetInput, int targetOutput)
{
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO devInfoSet = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr,
                                               DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfoSet == INVALID_HANDLE_VALUE)
        return QString();

    const QString wantedContainer = hidppContainerId(longPath);
    QString found;
    for (DWORD index = 0; found.isEmpty(); ++index) {
        SP_DEVICE_INTERFACE_DATA ifData;
        ZeroMemory(&ifData, sizeof(ifData));
        ifData.cbSize = sizeof(ifData);
        if (!SetupDiEnumDeviceInterfaces(devInfoSet, nullptr, &hidGuid, index, &ifData))
            break;

        DWORD required = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfoSet, &ifData, nullptr, 0, &required, nullptr);
        if (required == 0)
            continue;
        QByteArray detailBuffer(static_cast<int>(required), 0);
        auto *detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(detailBuffer.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(devInfoSet, &ifData, detail, required,
                                              nullptr, nullptr))
            continue;

        const QString path = QString::fromWCharArray(detail->DevicePath);
        if (path.isEmpty() || path.compare(longPath, Qt::CaseInsensitive) == 0)
            continue;

        HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), 0,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        HIDD_ATTRIBUTES attrs;
        ZeroMemory(&attrs, sizeof(attrs));
        attrs.Size = sizeof(attrs);
        bool matched = false;
        if (HidD_GetAttributes(h, &attrs)
                && attrs.VendorID == vendorId && attrs.ProductID == productId) {
            PHIDP_PREPARSED_DATA pp = nullptr;
            if (HidD_GetPreparsedData(h, &pp)) {
                HIDP_CAPS caps;
                ZeroMemory(&caps, sizeof(caps));
                if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS
                        && caps.UsagePage == targetPage && caps.Usage == targetUsage
                        && caps.InputReportByteLength == targetInput
                        && caps.OutputReportByteLength == targetOutput) {
                    const QString container = hidppContainerId(path);
                    matched = wantedContainer.isEmpty() || container.isEmpty()
                            || container == wantedContainer;
                }
                HidD_FreePreparsedData(pp);
            }
        }
        CloseHandle(h);
        if (matched)
            found = path;
    }
    SetupDiDestroyDeviceInfoList(devInfoSet);
    return found;
}

bool hidppIsReceiver(const BatteryProtocols::Context &ctx)
{
    static const QSet<quint16> receiverPids = {
        0xC548, 0xC52B, 0xC532, 0xC52F, 0xC518, 0xC51A, 0xC51B, 0xC521,
        0xC525, 0xC526, 0xC52E, 0xC531, 0xC534, 0xC535, 0xC537,
        0xC539, 0xC53A, 0xC53D, 0xC53F, 0xC541, 0xC545, 0xC547, 0xC54D, 0xC54F
    };
    if (receiverPids.contains(ctx.productId))
        return true;
    return (ctx.productName + QLatin1Char(' ') + ctx.friendlyName)
            .toLower().contains(QStringLiteral("receiver"));
}

const int kHidppTimeoutMs = 600;
const int kHidppPingTimeoutMs = 500;
const int kHidppFeatureUnified = 0x1004;
const int kHidppFeatureStatus = 0x1000;
const int kHidppFeatureVoltage = 0x1001;
const int kHidppFeatureAdc = 0x1F20;

struct HidppChannel {
    HANDLE longDev = INVALID_HANDLE_VALUE;
    HANDLE shortDev = INVALID_HANDLE_VALUE;
    int swidIndex = 0;
    bool error = false;
    quint8 errorCode = 0;
    int lastReplyLength = 0;

    ~HidppChannel()
    {
        if (longDev != INVALID_HANDLE_VALUE)
            CloseHandle(longDev);
        if (shortDev != INVALID_HANDLE_VALUE)
            CloseHandle(shortDev);
    }
};

bool hidppHandleReply(HidppChannel &ch, quint8 idx, quint8 featureIndex, quint8 fnByte,
                      const QByteArray &reply, QByteArray *params)
{
    if (reply.size() < 4 || static_cast<quint8>(reply.at(1)) != idx)
        return false;
    const quint8 cmd = static_cast<quint8>(reply.at(2));
    if ((cmd == 0x8F || cmd == 0xFF) && reply.size() >= 6
            && static_cast<quint8>(reply.at(3)) == featureIndex
            && static_cast<quint8>(reply.at(4)) == fnByte) {
        ch.error = true;
        ch.errorCode = static_cast<quint8>(reply.at(5));
        return false;
    }
    if (cmd == featureIndex && static_cast<quint8>(reply.at(3)) == fnByte) {
        ch.lastReplyLength = reply.size() - 4;
        if (params)
            *params = reply.mid(4);
        return true;
    }
    return false;
}

bool hidppRequest(HidppChannel &ch, quint8 idx, quint8 featureIndex, quint8 func,
                  const QByteArray &params, QByteArray *replyParams,
                  int timeoutMs = kHidppTimeoutMs)
{
    ch.error = false;
    ch.errorCode = 0;
    ch.lastReplyLength = 0;
    static const quint8 swids[] = { 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F };
    const quint8 swid = swids[ch.swidIndex % 6];
    ch.swidIndex = (ch.swidIndex + 1) % 6;
    const quint8 fnByte = static_cast<quint8>((func << 4) | swid);

    QByteArray frame(20, '\0');
    frame[0] = static_cast<char>(0x11);
    frame[1] = static_cast<char>(idx);
    frame[2] = static_cast<char>(featureIndex);
    frame[3] = static_cast<char>(fnByte);
    for (int i = 0; i < params.size() && i < 16; ++i)
        frame[4 + i] = params.at(i);

    if (!hidWriteReport(ch.longDev, frame, 500)) {
        ch.lastReplyLength = 0;
        return false;
    }

    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeoutMs);
    while (GetTickCount64() < deadline) {
        const int remaining = static_cast<int>(deadline - GetTickCount64());
        if (remaining <= 0)
            break;
        const int slice = qBound(4, remaining, 20);
        const QByteArray longReply = hidReadReport(ch.longDev, 64, slice);
        if (!longReply.isEmpty()) {
            QByteArray matched;
            if (hidppHandleReply(ch, idx, featureIndex, fnByte, longReply, &matched)) {
                if (replyParams)
                    *replyParams = matched;
                return true;
            }
            if (ch.error)
                return false;
        }
        if (ch.shortDev != INVALID_HANDLE_VALUE) {
            const QByteArray shortReply = hidReadReport(ch.shortDev, 64, 4);
            if (!shortReply.isEmpty()) {
                QByteArray matched;
                if (hidppHandleReply(ch, idx, featureIndex, fnByte, shortReply, &matched)) {
                    if (replyParams)
                        *replyParams = matched;
                    return true;
                }
                if (ch.error)
                    return false;
            }
        }
    }
    return false;
}

int hidppFeatureIndex(HidppChannel &ch, quint8 idx, int featureId)
{
    QByteArray params(2, '\0');
    params[0] = static_cast<char>((featureId >> 8) & 0xFF);
    params[1] = static_cast<char>(featureId & 0xFF);
    QByteArray reply;
    if (!hidppRequest(ch, idx, 0x00, 0x00, params, &reply) || reply.isEmpty())
        return 0;
    return static_cast<quint8>(reply.at(0));
}

bool hidppPing(HidppChannel &ch, quint8 idx, int timeoutMs = kHidppPingTimeoutMs)
{
    return hidppRequest(ch, idx, 0x00, 0x01, QByteArray(), nullptr, timeoutMs);
}

int hidppVoltageToPercent(int mv)
{
    static const int curve[][2] = {
        { 4186, 100 }, { 4067, 90 }, { 3989, 80 }, { 3922, 70 }, { 3859, 60 },
        { 3811, 50 }, { 3778, 40 }, { 3751, 30 }, { 3717, 20 }, { 3671, 10 },
        { 3646, 5 }, { 3579, 2 }, { 3500, 0 }
    };
    if (mv >= curve[0][0])
        return 100;
    constexpr int count = static_cast<int>(sizeof(curve) / sizeof(curve[0]));
    for (int i = 0; i + 1 < count; ++i) {
        if (mv >= curve[i + 1][0]) {
            const int hiMv = curve[i][0];
            const int hiPct = curve[i][1];
            const int loMv = curve[i + 1][0];
            const int loPct = curve[i + 1][1];
            return qRound(loPct + (mv - loMv) * (hiPct - loPct) / double(hiMv - loMv));
        }
    }
    return 0;
}

bool hidppParseBatteryFeature(int feature, const QByteArray &p,
                              int *level, bool *charging, bool *chargingKnown)
{
    if (p.size() < 3)
        return false;
    *chargingKnown = true;
    if (feature == kHidppFeatureUnified) {
        const int percent = static_cast<quint8>(p.at(0));
        const int flags = static_cast<quint8>(p.at(1));
        const int status = static_cast<quint8>(p.at(2));
        const bool externalPower = p.size() >= 4
                && (static_cast<quint8>(p.at(3)) == 1 || static_cast<quint8>(p.at(3)) == 2);
        if (status == 1 || status == 2)
            *charging = true;
        else if (status == 3)
            *charging = externalPower && (percent == 0 || percent == 100);
        else
            *charging = false;
        if (percent > 0 && percent <= 100) {
            *level = percent;
            return true;
        }
        if (percent == 0) {
            int approx = -1;
            if (flags == 8)
                approx = 90;
            else if (flags == 4)
                approx = 50;
            else if (flags == 2)
                approx = 20;
            else if (flags == 1)
                approx = 5;
            if (approx > 0) {
                *level = approx;
                return true;
            }
        }
        return false;
    }
    if (feature == kHidppFeatureStatus) {
        const int percent = static_cast<quint8>(p.at(0));
        const int status = static_cast<quint8>(p.at(2));
        *charging = status >= 1 && status <= 4;
        if (percent > 0 && percent <= 100) {
            *level = percent;
            return true;
        }
        return false;
    }
    if (feature == kHidppFeatureVoltage || feature == kHidppFeatureAdc) {
        const int flags = static_cast<quint8>(p.at(2));
        if (feature == kHidppFeatureAdc && (flags & 0x01) == 0)
            return false;
        const int mv = (static_cast<quint8>(p.at(0)) << 8)
                | static_cast<quint8>(p.at(1));
        if (mv < 2500)
            return false;
        if (feature == kHidppFeatureVoltage) {
            if (flags & 0x80) {
                const int statusCode = flags & 0x07;
                if (statusCode == 1) {
                    *level = 100;
                    *charging = true;
                    return true;
                }
                if (statusCode == 2) {
                    *level = hidppVoltageToPercent(mv);
                    *charging = false;
                    return true;
                }
                *level = qMin(hidppVoltageToPercent(mv), 99);
                *charging = true;
                return true;
            }
            *level = hidppVoltageToPercent(mv);
            *charging = false;
            return true;
        }
        *charging = (flags & 0x02) != 0;
        const int levelValue = hidppVoltageToPercent(mv);
        *level = *charging ? qMin(levelValue, 99) : levelValue;
        return true;
    }
    return false;
}

bool hidppReadRegister(HidppChannel &ch, quint8 idx, quint8 reg,
                       QByteArray *params, int timeoutMs = kHidppTimeoutMs)
{
    if (ch.shortDev == INVALID_HANDLE_VALUE)
        return false;
    ch.error = false;
    ch.errorCode = 0;
    ch.lastReplyLength = 0;
    QByteArray frame(7, '\0');
    frame[0] = static_cast<char>(0x10);
    frame[1] = static_cast<char>(idx);
    frame[2] = static_cast<char>(0x81);
    frame[3] = static_cast<char>(reg);
    if (!hidWriteReport(ch.shortDev, frame, 500))
        return false;

    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeoutMs);
    while (GetTickCount64() < deadline) {
        const int remaining = static_cast<int>(deadline - GetTickCount64());
        if (remaining <= 0)
            break;
        const QByteArray shortReply = hidReadReport(ch.shortDev, 64, qBound(4, remaining, 20));
        const QByteArray longReply = shortReply.isEmpty()
                ? hidReadReport(ch.longDev, 64, qBound(4, remaining, 12))
                : QByteArray();
        const QByteArray reply = !shortReply.isEmpty() ? shortReply : longReply;
        if (reply.size() < 4 || static_cast<quint8>(reply.at(1)) != idx)
            continue;
        const quint8 cmd = static_cast<quint8>(reply.at(2));
        if ((cmd == 0x8F || cmd == 0xFF) && reply.size() >= 6
                && static_cast<quint8>(reply.at(3)) == 0x81
                && static_cast<quint8>(reply.at(4)) == reg) {
            ch.error = true;
            ch.errorCode = static_cast<quint8>(reply.at(5));
            return false;
        }
        if (cmd == 0x81 && static_cast<quint8>(reply.at(3)) == reg) {
            ch.lastReplyLength = reply.size() - 4;
            if (params)
                *params = reply.mid(4);
            return true;
        }
    }
    return false;
}

bool hidppParseRegisterBattery(quint8 reg, const QByteArray &p,
                               int *level, bool *charging)
{
    if (reg == 0x0D) {
        if (p.size() < 3)
            return false;
        const int charge = static_cast<quint8>(p.at(0));
        if (charge <= 0 || charge > 100)
            return false;
        const int status = static_cast<quint8>(p.at(2)) & 0xF0;
        *level = charge;
        *charging = status == 0x50 || status == 0x90;
        return true;
    }
    if (reg == 0x07) {
        if (p.size() < 2)
            return false;
        const int status = static_cast<quint8>(p.at(0));
        const int chargingByte = static_cast<quint8>(p.at(1));
        *charging = (chargingByte & 0x21) == 0x21 || (chargingByte & 0x22) == 0x22;
        switch (status) {
        case 7: *level = 90; return true;
        case 5: *level = 50; return true;
        case 3: *level = 20; return true;
        case 1: *level = 5; return true;
        default: return false;
        }
    }
    return false;
}

QString hidppReadName(HidppChannel &ch, quint8 idx, int nameFeature)
{
    if (nameFeature <= 0)
        return QString();
    QByteArray reply;
    if (!hidppRequest(ch, idx, static_cast<quint8>(nameFeature), 0x00, QByteArray(), &reply)
            || reply.isEmpty())
        return QString();
    const int length = static_cast<quint8>(reply.at(0));
    if (length <= 0 || length > 256)
        return QString();
    QByteArray raw;
    for (int offset = 0; offset < length && raw.size() < length; ) {
        QByteArray param(1, static_cast<char>(offset));
        if (!hidppRequest(ch, idx, static_cast<quint8>(nameFeature), 0x01, param, &reply)
                || reply.isEmpty())
            break;
        const int take = qMin(reply.size(), length - raw.size());
        if (take <= 0)
            break;
        raw.append(reply.left(take));
        offset += take;
    }
    return QString::fromUtf8(raw).trimmed();
}

QString hidppReadKind(HidppChannel &ch, quint8 idx, int nameFeature)
{
    if (nameFeature <= 0)
        return QString();
    QByteArray reply;
    if (!hidppRequest(ch, idx, static_cast<quint8>(nameFeature), 0x02, QByteArray(), &reply)
            || reply.isEmpty())
        return QString();
    switch (static_cast<quint8>(reply.at(0))) {
    case 0:
    case 2:
        return QStringLiteral("keyboard");
    case 3:
    case 4:
    case 5:
        return QStringLiteral("mouse");
    default:
        return QString();
    }
}

} // namespace

class LogitechHidppAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("logitech-hidpp"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x046D
                && ctx.usagePage == 0xFF00 && ctx.usage == 0x0002
                && ctx.inputReportLength >= 20 && ctx.outputReportLength >= 20;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();

        HidppChannel ch;
        ch.longDev = openHidTransport(ctx.path);
        if (ch.longDev == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open long failed");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("open"), false, -1, result.note);
            return result;
        }
        const QString shortPath = findHidppSiblingPath(ctx.path, ctx.vendorId, ctx.productId,
                                                        0xFF00, 0x0001, 7, 7);
        if (!shortPath.isEmpty())
            ch.shortDev = openHidTransport(shortPath);
        batteryDiagEvent(result.protocol, QStringLiteral("open"), true, 0,
                         QStringLiteral("long=%1 short=%2")
                         .arg(shortPath.isEmpty() ? QStringLiteral("none") : QStringLiteral("ok"),
                              ch.shortDev != INVALID_HANDLE_VALUE ? QStringLiteral("ok")
                                                                   : QStringLiteral("none")));

        const bool receiver = hidppIsReceiver(ctx);
        QList<int> slotList;
        if (receiver) {
            for (int slot = 1; slot <= 6; ++slot)
                slotList.append(slot);
        } else {
            slotList.append(0xFF);
        }

        bool found = false;
        bool deviceAnswered = false;
        QString lastNote;
        for (int slotValue : slotList) {
            const quint8 idx = static_cast<quint8>(slotValue);
            if (hidppPing(ch, idx)) {
                deviceAnswered = true;
                int level = -1;
                bool charging = false;
                bool chargingKnown = false;
                const int features[] = {
                    kHidppFeatureUnified, kHidppFeatureStatus,
                    kHidppFeatureVoltage, kHidppFeatureAdc
                };
                for (int feature : features) {
                    const int featureIndex = hidppFeatureIndex(ch, idx, feature);
                    if (featureIndex <= 0)
                        continue;
                    const quint8 func = feature == kHidppFeatureUnified ? 0x01 : 0x00;
                    QByteArray reply;
                    const bool ok = hidppRequest(ch, idx, static_cast<quint8>(featureIndex),
                                                 func, QByteArray(), &reply);
                    if (ok && hidppParseBatteryFeature(feature, reply.left(ch.lastReplyLength),
                                                       &level, &charging, &chargingKnown)) {
                        batteryDiagEvent(result.protocol, QStringLiteral("battery"), true, level,
                                         QStringLiteral("slot=%1 feature=0x%2 len=%3 charging=%4")
                                         .arg(slotValue)
                                         .arg(feature, 4, 16, QLatin1Char('0'))
                                         .arg(ch.lastReplyLength)
                                         .arg(charging ? 1 : 0),
                                         QByteArray(), reply.left(ch.lastReplyLength));
                        found = true;
                        break;
                    }
                    if (!ok && ch.error)
                        lastNote = QStringLiteral("feature 0x%1 error 0x%2")
                                .arg(feature, 4, 16, QLatin1Char('0'))
                                .arg(ch.errorCode, 2, 16, QLatin1Char('0'));
                }
                if (found) {
                    result.battery = level;
                    result.charging = charging;
                    result.chargingKnown = chargingKnown;
                    result.suggestedConnection = receiver ? QStringLiteral("2.4G") : QString();
                    const int nameFeature = hidppFeatureIndex(ch, idx, 0x0005);
                    const QString deviceName = hidppReadName(ch, idx, nameFeature);
                    if (!deviceName.isEmpty()) {
                        const bool hasBrand = deviceName.contains(QStringLiteral("logitech"),
                                                                  Qt::CaseInsensitive);
                        result.suggestedName = hasBrand ? deviceName
                                                        : QStringLiteral("Logitech ") + deviceName;
                    }
                    const QString kind = hidppReadKind(ch, idx, nameFeature);
                    if (!kind.isEmpty())
                        result.suggestedType = kind;
                    break;
                }
                continue;
            }

            if (ch.error && ch.errorCode == 0x01 && ch.shortDev != INVALID_HANDLE_VALUE) {
                int level = -1;
                bool charging = false;
                const quint8 registers[] = { 0x0D, 0x07 };
                for (quint8 reg : registers) {
                    QByteArray reply;
                    if (!hidppReadRegister(ch, idx, reg, &reply))
                        continue;
                    if (hidppParseRegisterBattery(reg, reply.left(ch.lastReplyLength),
                                                  &level, &charging)) {
                        batteryDiagEvent(result.protocol, QStringLiteral("register"), true, level,
                                         QStringLiteral("slot=%1 reg=0x%2 len=%3")
                                         .arg(slotValue)
                                         .arg(reg, 2, 16, QLatin1Char('0'))
                                         .arg(ch.lastReplyLength));
                        found = true;
                        break;
                    }
                }
                if (found) {
                    result.battery = level;
                    result.charging = charging;
                    result.chargingKnown = true;
                    result.suggestedConnection = receiver ? QStringLiteral("2.4G") : QString();
                    const int nameFeature = hidppFeatureIndex(ch, idx, 0x0005);
                    const QString deviceName = hidppReadName(ch, idx, nameFeature);
                    if (!deviceName.isEmpty()) {
                        const bool hasBrand = deviceName.contains(QStringLiteral("logitech"),
                                                                  Qt::CaseInsensitive);
                        result.suggestedName = hasBrand ? deviceName
                                                        : QStringLiteral("Logitech ") + deviceName;
                    }
                    const QString kind = hidppReadKind(ch, idx, nameFeature);
                    if (!kind.isEmpty())
                        result.suggestedType = kind;
                    break;
                }
                continue;
            }

            if (ch.error) {
                switch (ch.errorCode) {
                case 0x04:
                case 0x09:
                    lastNote = QStringLiteral("slot %1 unreachable/offline").arg(slotValue);
                    break;
                case 0x08:
                    lastNote = QStringLiteral("slot %1 empty").arg(slotValue);
                    break;
                default:
                    lastNote = QStringLiteral("slot %1 error 0x%2")
                            .arg(slotValue).arg(ch.errorCode, 2, 16, QLatin1Char('0'));
                    break;
                }
            } else {
                lastNote = QStringLiteral("slot %1 no answer (asleep)").arg(slotValue);
            }
        }

        if (!found) {
            result.note = lastNote.isEmpty() ? QStringLiteral("no battery reading") : lastNote;
            if (!deviceAnswered)
                result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("result"), false, -1, result.note);
        } else {
            batteryDiagEvent(result.protocol, QStringLiteral("result"), true, result.battery,
                             QStringLiteral("battery=%1").arg(result.battery));
        }
        return result;
    }
};

// ============ 声明式协议族执行器（输出/Feature/被动监听） ============

struct Rule {
    int at = 0;
    quint8 eq = 0;
    quint8 mask = 0xFF;
};

struct SpanRule {
    int at = 0;
    int count = 0;
    int minValue = 0;
    int maxValue = 0;
};

struct ChecksumRule {
    int start = 0;
    int end = 0;
    bool xorKind = false;
    QList<quint8> equals;
};

struct VariantSpec {
    QList<Rule> when;
    QList<Rule> require;
    QList<Rule> asleep;
    int percentAt = 0;
    int percentMin = 0;
    int percentMax = 100;
    quint8 percentMask = 0xFF;
    bool hasCharging = false;
    Rule charging;
    bool chargingAlways = false;
};

struct ReplySpec {
    int length = -1;
    QList<Rule> match;
    QList<SpanRule> spans;
    bool hasChecksum = false;
    ChecksumRule checksum;
    QList<Rule> asleep;
    bool linkOnly = false;
    bool hasOnline = false;
    Rule online;
    QList<VariantSpec> variants;
};

struct GateSpec {
    bool present = false;
    QByteArray request;
    int length = -1;
    QList<Rule> match;
    QList<SpanRule> spans;
    bool hasChecksum = false;
    ChecksumRule checksum;
    Rule online;
    bool hasOffline = false;
    Rule offline;
};

struct ReadSpec {
    QString name;
    QString transport;
    QByteArray request;
    int timeoutMs = 1000;
    int maxReads = 8;
    int waitMs = 0;
    int sequenceAt = -1;
    bool linkOnly = false;
    QList<QByteArray> prelude;
    int preludeDelayMs = 0;
    QStringList controlFallback;
    GateSpec gate;
    QList<ReplySpec> replies;
};

struct DeviceRow {
    quint16 vid = 0;
    quint16 pid = 0;
    QString name;
    QString productString;
    QString kind;
};

struct FamilySpec {
    QString id;
    QString name;
    QString kind;
    QList<DeviceRow> devices;
    QList<QPair<quint16, quint16>> collections;
    int interfaceNumber = -1;
    int inputId = -1;
    int inputLength = 0;
    int outputId = -1;
    int outputLength = 0;
    int featureId = -1;
    int featureLength = 0;
    QList<ReadSpec> reads;
};

Rule parseRule(const QJsonObject &o)
{
    Rule r;
    r.at = o.value(QStringLiteral("at")).toInt();
    r.eq = static_cast<quint8>(o.value(QStringLiteral("eq")).toInt());
    r.mask = static_cast<quint8>(o.value(QStringLiteral("mask")).toInt(255));
    return r;
}

QList<Rule> parseRuleList(const QJsonValue &v)
{
    QList<Rule> out;
    if (v.isObject()) {
        out.append(parseRule(v.toObject()));
    } else if (v.isArray()) {
        const QJsonArray arr = v.toArray();
        for (const QJsonValue &item : arr) {
            if (item.isObject())
                out.append(parseRule(item.toObject()));
        }
    }
    return out;
}

SpanRule parseSpan(const QJsonObject &o)
{
    SpanRule s;
    s.at = o.value(QStringLiteral("at")).toInt();
    s.count = o.value(QStringLiteral("count")).toInt();
    s.minValue = o.value(QStringLiteral("min")).toInt();
    s.maxValue = o.value(QStringLiteral("max")).toInt();
    return s;
}

ChecksumRule parseChecksum(const QJsonValue &v, bool *has)
{
    ChecksumRule c;
    *has = false;
    if (!v.isObject())
        return c;
    const QJsonObject o = v.toObject();
    *has = true;
    c.start = o.value(QStringLiteral("start")).toInt();
    c.end = o.value(QStringLiteral("end")).toInt();
    c.xorKind = o.value(QStringLiteral("kind")).toString() == QLatin1String("xor");
    const QJsonArray eq = o.value(QStringLiteral("equals")).toArray();
    for (const QJsonValue &item : eq)
        c.equals.append(static_cast<quint8>(item.toInt()));
    return c;
}

ReplySpec parseReply(const QJsonObject &o)
{
    ReplySpec r;
    if (o.contains(QStringLiteral("length")))
        r.length = o.value(QStringLiteral("length")).toInt();
    r.match = parseRuleList(o.value(QStringLiteral("match")));
    const QJsonArray spans = o.value(QStringLiteral("spans")).toArray();
    for (const QJsonValue &item : spans) {
        if (item.isObject())
            r.spans.append(parseSpan(item.toObject()));
    }
    r.checksum = parseChecksum(o.value(QStringLiteral("checksum")), &r.hasChecksum);
    r.asleep = parseRuleList(o.value(QStringLiteral("asleep")));
    r.linkOnly = o.value(QStringLiteral("linkOnly")).toBool(false);
    if (o.value(QStringLiteral("online")).isObject()) {
        r.hasOnline = true;
        r.online = parseRule(o.value(QStringLiteral("online")).toObject());
    }
    const QJsonArray variants = o.value(QStringLiteral("variants")).toArray();
    for (const QJsonValue &item : variants) {
        if (!item.isObject())
            continue;
        const QJsonObject vo = item.toObject();
        VariantSpec v;
        v.when = parseRuleList(vo.value(QStringLiteral("when")));
        v.require = parseRuleList(vo.value(QStringLiteral("require")));
        v.asleep = parseRuleList(vo.value(QStringLiteral("asleep")));
        const QJsonObject p = vo.value(QStringLiteral("percent")).toObject();
        v.percentAt = p.value(QStringLiteral("at")).toInt();
        v.percentMin = p.value(QStringLiteral("min")).toInt();
        v.percentMax = p.value(QStringLiteral("max")).toInt(100);
        v.percentMask = static_cast<quint8>(p.value(QStringLiteral("mask")).toInt(255));
        const QJsonValue ch = vo.value(QStringLiteral("charging"));
        if (ch.isObject()) {
            v.hasCharging = true;
            v.charging = parseRule(ch.toObject());
        }
        v.chargingAlways = vo.value(QStringLiteral("chargingAlways")).toBool(false);
        r.variants.append(v);
    }
    return r;
}

GateSpec parseGate(const QJsonValue &v)
{
    GateSpec g;
    if (!v.isObject())
        return g;
    const QJsonObject o = v.toObject();
    g.present = true;
    g.request = parseHexBytes(o.value(QStringLiteral("request")).toString());
    if (o.contains(QStringLiteral("length")) && !o.value(QStringLiteral("length")).isNull())
        g.length = o.value(QStringLiteral("length")).toInt();
    g.match = parseRuleList(o.value(QStringLiteral("match")));
    const QJsonArray spans = o.value(QStringLiteral("spans")).toArray();
    for (const QJsonValue &item : spans) {
        if (item.isObject())
            g.spans.append(parseSpan(item.toObject()));
    }
    g.checksum = parseChecksum(o.value(QStringLiteral("checksum")), &g.hasChecksum);
    g.online = parseRule(o.value(QStringLiteral("online")).toObject());
    if (o.value(QStringLiteral("offline")).isObject()) {
        g.hasOffline = true;
        g.offline = parseRule(o.value(QStringLiteral("offline")).toObject());
    }
    return g;
}

ReadSpec parseRead(const QJsonObject &o)
{
    ReadSpec r;
    r.name = o.value(QStringLiteral("name")).toString();
    r.transport = o.value(QStringLiteral("transport")).toString();
    r.request = parseHexBytes(o.value(QStringLiteral("request")).toString());
    r.timeoutMs = o.value(QStringLiteral("timeoutMs")).toInt(1000);
    r.maxReads = o.value(QStringLiteral("maxReads")).toInt(8);
    r.waitMs = o.value(QStringLiteral("waitMs")).toInt(0);
    if (o.contains(QStringLiteral("sequenceAt")) && !o.value(QStringLiteral("sequenceAt")).isNull())
        r.sequenceAt = o.value(QStringLiteral("sequenceAt")).toInt(-1);
    const QJsonArray prelude = o.value(QStringLiteral("prelude")).toArray();
    for (const QJsonValue &item : prelude)
        r.prelude.append(parseHexBytes(item.toString()));
    r.preludeDelayMs = o.value(QStringLiteral("preludeDelayMs")).toInt(0);
    const QJsonArray fallback = o.value(QStringLiteral("controlFallback")).toArray();
    for (const QJsonValue &item : fallback)
        r.controlFallback.append(item.toString());
    r.gate = parseGate(o.value(QStringLiteral("gate")));
    if (o.value(QStringLiteral("reply")).isObject()) {
        const ReplySpec reply = parseReply(o.value(QStringLiteral("reply")).toObject());
        r.linkOnly = r.linkOnly || reply.linkOnly;
        r.replies.append(reply);
    }
    const QJsonArray replies = o.value(QStringLiteral("replies")).toArray();
    for (const QJsonValue &item : replies) {
        if (!item.isObject())
            continue;
        const ReplySpec reply = parseReply(item.toObject());
        r.linkOnly = r.linkOnly || reply.linkOnly;
        r.replies.append(reply);
    }
    return r;
}

FamilySpec parseFamily(const QJsonObject &o)
{
    FamilySpec f;
    f.id = o.value(QStringLiteral("id")).toString();
    f.name = o.value(QStringLiteral("name")).toString();
    f.kind = o.value(QStringLiteral("kind")).toString();
    const QJsonArray devs = o.value(QStringLiteral("devices")).toArray();
    for (const QJsonValue &item : devs) {
        const QJsonObject d = item.toObject();
        DeviceRow row;
        row.vid = static_cast<quint16>(d.value(QStringLiteral("vid")).toInt());
        row.pid = static_cast<quint16>(d.value(QStringLiteral("pid")).toInt());
        row.name = d.value(QStringLiteral("name")).toString();
        row.productString = d.value(QStringLiteral("productString")).toString();
        row.kind = d.value(QStringLiteral("kind")).toString();
        f.devices.append(row);
    }
    const QJsonArray cols = o.value(QStringLiteral("collections")).toArray();
    for (const QJsonValue &item : cols) {
        const QJsonObject c = item.toObject();
        f.collections.append(qMakePair(static_cast<quint16>(c.value(QStringLiteral("page")).toInt()),
                                       static_cast<quint16>(c.value(QStringLiteral("usage")).toInt())));
    }
    if (o.contains(QStringLiteral("interface")))
        f.interfaceNumber = o.value(QStringLiteral("interface")).toInt(-1);
    const QJsonObject reports = o.value(QStringLiteral("reports")).toObject();
    auto parseReport = [&reports](const QString &dir, int *id, int *len) {
        if (!reports.value(dir).isObject())
            return;
        const QJsonObject r = reports.value(dir).toObject();
        *id = r.value(QStringLiteral("id")).toInt();
        *len = r.value(QStringLiteral("length")).toInt();
    };
    parseReport(QStringLiteral("input"), &f.inputId, &f.inputLength);
    parseReport(QStringLiteral("output"), &f.outputId, &f.outputLength);
    parseReport(QStringLiteral("feature"), &f.featureId, &f.featureLength);
    const QJsonArray reads = o.value(QStringLiteral("reads")).toArray();
    for (const QJsonValue &item : reads) {
        if (item.isObject())
            f.reads.append(parseRead(item.toObject()));
    }
    return f;
}

const QList<FamilySpec> &familySpecs()
{
    static const QList<FamilySpec> specs = []() {
        QList<FamilySpec> list;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray(batteryProtocolFamiliesJson()));
        for (const QJsonValue &item : doc.array()) {
            if (item.isObject())
                list.append(parseFamily(item.toObject()));
        }
        return list;
    }();
    return specs;
}

bool ruleHolds(const QByteArray &data, const Rule &r)
{
    return r.at >= 0 && r.at < data.size()
            && (static_cast<quint8>(data.at(r.at)) & r.mask) == (r.eq & r.mask);
}

bool anyRuleHolds(const QByteArray &data, const QList<Rule> &rules)
{
    for (const Rule &r : rules) {
        if (ruleHolds(data, r))
            return true;
    }
    return false;
}

bool allRulesHold(const QByteArray &data, const QList<Rule> &rules)
{
    for (const Rule &r : rules) {
        if (!ruleHolds(data, r))
            return false;
    }
    return true;
}

bool checksumOk(const QByteArray &data, const ChecksumRule &c)
{
    if (c.start < 0 || c.end < c.start || c.end > data.size())
        return false;
    quint8 acc = 0;
    for (int i = c.start; i < c.end; ++i) {
        const quint8 b = static_cast<quint8>(data.at(i));
        if (c.xorKind)
            acc ^= b;
        else
            acc = static_cast<quint8>(acc + b);
    }
    return c.equals.contains(acc);
}

bool envelopeOk(const QByteArray &data, const QList<Rule> &match,
                const QList<SpanRule> &spans, bool hasChecksum,
                const ChecksumRule &checksum, int length)
{
    if (length >= 0 && data.size() != length)
        return false;
    for (const Rule &r : match) {
        if (r.at < 0 || r.at >= data.size())
            return false;
    }
    for (const SpanRule &s : spans) {
        if (s.at < 0 || s.count <= 0 || s.at + s.count > data.size())
            return false;
        for (int i = s.at; i < s.at + s.count; ++i) {
            const int b = static_cast<quint8>(data.at(i));
            if (b < s.minValue || b > s.maxValue)
                return false;
        }
    }
    if (hasChecksum) {
        if (checksum.end > data.size())
            return false;
        if (!checksumOk(data, checksum))
            return false;
    }
    if (!allRulesHold(data, match))
        return false;
    return true;
}

enum class FrameState { SilentlyNo = 0, Reading, Asleep };
struct FrameOutcome {
    FrameState state = FrameState::SilentlyNo;
    int battery = -1;
    bool charging = false;
    bool chargingKnown = false;
    bool linkKnown = false;
    bool linkOnline = false;
    QString note;
};

FrameOutcome parseReplyFrame(const ReplySpec &spec, const QByteArray &data)
{
    FrameOutcome out;
    if (!envelopeOk(data, spec.match, spec.spans, spec.hasChecksum, spec.checksum, spec.length)) {
        out.note = QStringLiteral("reply envelope rejected");
        return out;
    }
    if (anyRuleHolds(data, spec.asleep)) {
        out.state = FrameState::Asleep;
        out.note = QStringLiteral("reply says asleep/offline");
        return out;
    }
    if (spec.linkOnly) {
        out.linkKnown = true;
        if (spec.hasOnline && ruleHolds(data, spec.online)) {
            out.state = FrameState::Reading;
            out.linkOnline = true;
            out.note = QStringLiteral("link online");
        } else {
            out.state = FrameState::Asleep;
            out.linkOnline = false;
            out.note = QStringLiteral("link offline");
        }
        return out;
    }
    for (const VariantSpec &v : spec.variants) {
        bool fieldsInRange = v.percentAt >= 0 && v.percentAt < data.size();
        if (!fieldsInRange)
            continue;
        if (v.hasCharging && (v.charging.at < 0 || v.charging.at >= data.size()))
            continue;
        if (!allRulesHold(data, v.when))
            continue;
        if (anyRuleHolds(data, v.asleep)) {
            out.state = FrameState::Asleep;
            out.note = QStringLiteral("variant says asleep/offline");
            return out;
        }
        if (!allRulesHold(data, v.require)) {
            out.note = QStringLiteral("variant state rejected");
            continue;
        }
        const int level = static_cast<quint8>(data.at(v.percentAt)) & v.percentMask;
        if (level < v.percentMin || level > v.percentMax) {
            out.note = QStringLiteral("percent out of range");
            continue;
        }
        out.state = FrameState::Reading;
        out.battery = level;
        if (v.chargingAlways) {
            out.charging = true;
            out.chargingKnown = true;
        } else if (v.hasCharging) {
            out.charging = ruleHolds(data, v.charging);
            out.chargingKnown = true;
        }
        return out;
    }
    out.note = QStringLiteral("no reply layout applies");
    return out;
}

FrameOutcome parseReadFrame(const ReadSpec &read, const QByteArray &data)
{
    FrameOutcome last;
    for (const ReplySpec &spec : read.replies) {
        const FrameOutcome out = parseReplyFrame(spec, data);
        if (out.state != FrameState::SilentlyNo)
            return out;
        last = out;
    }
    return last;
}

int parseGateFrame(const GateSpec &gate, const QByteArray &data)
{
    if (!envelopeOk(data, gate.match, gate.spans, gate.hasChecksum, gate.checksum, gate.length))
        return -1;
    if (ruleHolds(data, gate.online))
        return 1;
    if (gate.hasOffline && ruleHolds(data, gate.offline))
        return 0;
    return -1;
}

bool familyMatches(const FamilySpec &family, const BatteryProtocols::Context &ctx)
{
    bool deviceMatch = false;
    const QString product = ctx.productName.trimmed();
    for (const DeviceRow &row : family.devices) {
        if (row.vid != ctx.vendorId || row.pid != ctx.productId)
            continue;
        if (!row.productString.isEmpty()
                && product.compare(row.productString.trimmed(), Qt::CaseInsensitive) != 0)
            continue;
        deviceMatch = true;
        break;
    }
    if (!deviceMatch)
        return false;
    if (family.interfaceNumber >= 0 && ctx.interfaceNumber != family.interfaceNumber)
        return false;
    bool collectionMatch = false;
    for (const auto &col : family.collections) {
        if (col.first == ctx.usagePage && col.second == ctx.usage) {
            collectionMatch = true;
            break;
        }
    }
    if (!collectionMatch)
        return false;
    if (family.inputLength > 0 && ctx.inputReportLength != family.inputLength)
        return false;
    if (family.outputLength > 0 && ctx.outputReportLength != family.outputLength)
        return false;
    if (family.featureLength > 0 && ctx.featureReportLength != family.featureLength)
        return false;
    return true;
}

QString familySuggestedType(const FamilySpec &family, quint16 vid, quint16 pid)
{
    for (const DeviceRow &row : family.devices) {
        if (row.vid == vid && row.pid == pid && !row.kind.isEmpty())
            return row.kind;
    }
    return family.kind;
}

QByteArray padToLength(const QByteArray &request, int length)
{
    QByteArray padded = request;
    if (length > padded.size())
        padded.append(QByteArray(length - padded.size(), '\0'));
    else if (length >= 0 && padded.size() > length)
        padded.truncate(length);
    return padded;
}

HANDLE openReadOverlapped(const QString &path)
{
    return CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),
                       GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                       nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
}

QByteArray readFeatureReport(HANDLE h, quint8 reportId, int length)
{
    if (length <= 0)
        return QByteArray();
    QByteArray buffer(length, '\0');
    buffer[0] = static_cast<char>(reportId);
    if (!HidD_GetFeature(h, buffer.data(), static_cast<ULONG>(buffer.size())))
        return QByteArray();
    return buffer;
}

bool writeFeatureReport(HANDLE h, const QByteArray &frame)
{
    return HidD_SetFeature(h, const_cast<char *>(frame.constData()), static_cast<ULONG>(frame.size())) != FALSE;
}

struct StreamPollResult {
    FrameState state = FrameState::SilentlyNo;
    bool sawFrame = false;
    QByteArray lastResponse;
    QString note;
};

template <typename ParseFn>
StreamPollResult pollInputStream(HANDLE h, const FamilySpec &family, const ReadSpec &read,
                                 const QByteArray &requestPadded, ParseFn parseFn)
{
    StreamPollResult result;
    if (family.inputLength <= 0) {
        result.note = QStringLiteral("no input report declared");
        return result;
    }
    const int readLength = family.inputLength - (family.inputId == 0 ? 1 : 0);
    if (readLength <= 0) {
        result.note = QStringLiteral("invalid input report length");
        return result;
    }
    QByteArray echo;
    if (!requestPadded.isEmpty()) {
        echo = family.inputId == 0 ? requestPadded.mid(1) : requestPadded;
    }
    const int timeout = read.timeoutMs > 0 ? read.timeoutMs : 1000;
    const int maxReads = read.maxReads > 0 ? read.maxReads : 8;
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(timeout);
    for (int attempt = 0; attempt < maxReads; ++attempt) {
        if (GetTickCount64() >= deadline)
            break;
        const int remaining = static_cast<int>(deadline - GetTickCount64());
        const int slice = qMax(1, qMin(timeout, remaining));
        const QByteArray frame = hidReadReport(h, readLength, slice);
        if (frame.isEmpty())
            break;
        if (!echo.isEmpty()) {
            const int n = qMin(echo.size(), frame.size());
            if (n > 0 && frame.left(n) == echo.left(n))
                continue;
        }
        result.sawFrame = true;
        result.lastResponse = frame;
        const FrameOutcome outcome = parseFn(frame);
        if (outcome.state == FrameState::Reading || outcome.state == FrameState::Asleep) {
            result.state = outcome.state;
            result.note = outcome.note;
            return result;
        }
        result.note = outcome.note;
    }
    return result;
}

struct ReadAttemptResult {
    int battery = -1;
    bool charging = false;
    bool chargingKnown = false;
    bool linkKnown = false;
    bool linkOnline = false;
    QString note;
    bool sent = false;
};

QByteArray nextFeatureSequence()
{
    static quint8 sequence = 0;
    sequence = static_cast<quint8>((sequence % 255) + 1);
    return QByteArray(1, static_cast<char>(sequence));
}

ReadAttemptResult exchangeOutputRead(HANDLE h, const FamilySpec &family, const ReadSpec &read,
                                      const QByteArray &request, const QString &protocolName,
                                      bool allowControlFallback, bool controlOnly = false)
{
    ReadAttemptResult result;
    const QByteArray padded = padToLength(request, family.outputLength > 0 ? family.outputLength : request.size());
    auto recordPoll = [&](const StreamPollResult &poll, const QString &tag) {
        FrameOutcome out;
        if (!poll.lastResponse.isEmpty())
            out = parseReadFrame(read, poll.lastResponse);
        if (out.linkKnown) {
            result.linkKnown = true;
            result.linkOnline = out.linkOnline;
        }
        const bool reading = poll.state == FrameState::Reading;
        QString detail;
        if (reading) {
            detail = out.linkKnown
                    ? (out.linkOnline ? QStringLiteral("link online") : QStringLiteral("link offline"))
                    : QStringLiteral("battery reply");
        } else if (poll.state == FrameState::Asleep) {
            detail = out.linkKnown ? QStringLiteral("link offline")
                                   : QStringLiteral("device asleep/offline");
        } else {
            detail = poll.note.isEmpty() ? QStringLiteral("no matching reply") : poll.note;
        }
        const int outcome = reading ? 0 : -1;
        batteryDiagEvent(protocolName, tag, reading, outcome, detail,
                         padded, poll.lastResponse);
        if (reading) {
            result.battery = out.battery;
            result.charging = out.charging;
            result.chargingKnown = out.chargingKnown;
            result.note.clear();
        } else {
            result.note = poll.note.isEmpty() ? QStringLiteral("no matching reply") : poll.note;
            if (!poll.lastResponse.isEmpty() && out.linkKnown)
                result.note = out.note;
        }
    };

    if (controlOnly) {
        if (HidD_SetOutputReport(h, const_cast<char *>(padded.constData()),
                                 static_cast<ULONG>(padded.size()))) {
            result.sent = true;
            StreamPollResult poll = pollInputStream(h, family, read, padded,
                [&read](const QByteArray &frame) { return parseReadFrame(read, frame); });
            recordPoll(poll, QStringLiteral("read"));
        } else {
            result.note = QStringLiteral("SetOutputReport failed");
            batteryDiagEvent(protocolName, QStringLiteral("write"), false, -1,
                             result.note, padded);
        }
        return result;
    }

    if (!hidWriteReport(h, padded, 500)) {
        result.note = QStringLiteral("output write failed");
        batteryDiagEvent(protocolName, QStringLiteral("write"), false, -1, result.note, padded);
        if (!allowControlFallback)
            return result;
    } else {
        result.sent = true;
        StreamPollResult poll = pollInputStream(h, family, read, padded,
            [&read](const QByteArray &frame) { return parseReadFrame(read, frame); });
        recordPoll(poll, QStringLiteral("read"));
        if (poll.state == FrameState::Reading || !allowControlFallback)
            return result;
    }

    // 部分设备忽略中断 OUT，普通写入无回包时经控制传输重发一次相同请求
    if (HidD_SetOutputReport(h, const_cast<char *>(padded.constData()),
                             static_cast<ULONG>(padded.size()))) {
        result.sent = true;
        StreamPollResult poll = pollInputStream(h, family, read, padded,
            [&read](const QByteArray &frame) { return parseReadFrame(read, frame); });
        recordPoll(poll, QStringLiteral("controlFallback-read"));
    } else {
        batteryDiagEvent(protocolName, QStringLiteral("controlFallback-write"), false, -1,
                         QStringLiteral("SetOutputReport failed"), padded);
    }
    return result;
}

int exchangeOutputGate(HANDLE h, const FamilySpec &family, const ReadSpec &read,
                       const QByteArray &request, const QString &protocolName)
{
    const QByteArray padded = padToLength(request, family.outputLength > 0 ? family.outputLength : request.size());
    if (!hidWriteReport(h, padded, 500)) {
        batteryDiagEvent(protocolName, QStringLiteral("gate-write"), false, -1,
                         QStringLiteral("output write failed"), padded);
        return -1;
    }
    StreamPollResult poll = pollInputStream(h, family, read, padded,
        [&read](const QByteArray &frame) {
            const int answer = parseGateFrame(read.gate, frame);
            FrameOutcome out;
            if (answer >= 0) {
                out.state = answer == 1 ? FrameState::Reading : FrameState::Asleep;
            }
            return out;
        });
    int answer = -1;
    if (poll.state == FrameState::Reading)
        answer = 1;
    else if (poll.state == FrameState::Asleep)
        answer = 0;
    batteryDiagEvent(protocolName, QStringLiteral("gate-read"), answer >= 0, answer,
                     answer == 1 ? QStringLiteral("online") : answer == 0 ? QStringLiteral("offline")
                                                                   : QStringLiteral("gate unanswered"),
                     padded, poll.lastResponse);
    return answer;
}

ReadAttemptResult exchangeFeatureRead(HANDLE h, const FamilySpec &family, const ReadSpec &read,
                                      const QByteArray &request, const QString &protocolName)
{
    ReadAttemptResult result;
    QByteArray padded = padToLength(request, family.featureLength > 0 ? family.featureLength : request.size());
    if (read.sequenceAt > 0 && read.sequenceAt < padded.size())
        padded[read.sequenceAt] = nextFeatureSequence().at(0);

    const QByteArray sent = padded;
    if (!writeFeatureReport(h, padded)) {
        result.note = QStringLiteral("setFeature failed");
        batteryDiagEvent(protocolName, QStringLiteral("setFeature"), false, -1, result.note, padded);
        return result;
    }
    result.sent = true;
    const quint8 reportId = padded.isEmpty() ? 0 : static_cast<quint8>(padded.at(0));
    const int length = family.featureLength > 0 ? family.featureLength : padded.size();

    auto acceptFrame = [&read, &result, &protocolName](const QByteArray &frame,
                                                       const QByteArray &requestFrame) {
        const FrameOutcome out = parseReadFrame(read, frame);
        if (out.linkKnown) {
            result.linkKnown = true;
            result.linkOnline = out.linkOnline;
        }
        batteryDiagEvent(protocolName, QStringLiteral("getFeature"),
                         out.state == FrameState::Reading,
                         out.state == FrameState::Reading
                           ? (out.linkKnown ? 0 : out.battery) : -1,
                         out.state == FrameState::Reading
                           ? (out.linkKnown ? out.note : QStringLiteral("battery reply"))
                           : out.state == FrameState::Asleep ? out.note
                           : (out.note.isEmpty() ? QStringLiteral("reply rejected") : out.note),
                         requestFrame, frame);
        if (out.state == FrameState::Reading) {
            result.battery = out.battery;
            result.charging = out.charging;
            result.chargingKnown = out.chargingKnown;
            return true;
        }
        if (out.state == FrameState::Asleep) {
            result.note = out.note;
            return true;
        }
        result.note = out.note;
        return false;
    };

    if (read.waitMs > 0) {
        const int attempts = qBound(1, read.maxReads, 4);
        for (int i = 0; i < attempts; ++i) {
            Sleep(static_cast<DWORD>(read.waitMs));
            const QByteArray raw = readFeatureReport(h, reportId, length);
            if (raw.isEmpty() || raw == sent)
                continue;
            if (acceptFrame(raw, sent))
                break;
        }
        return result;
    }

    const QByteArray raw = readFeatureReport(h, reportId, length);
    if (raw.isEmpty()) {
        batteryDiagEvent(protocolName, QStringLiteral("getFeature"), false, -1,
                         QStringLiteral("getFeature failed/empty"), sent);
        result.note = QStringLiteral("getFeature failed/empty");
        return result;
    }
    if (raw != sent)
        acceptFrame(raw, sent);
    return result;
}

int exchangeFeatureGate(HANDLE h, const FamilySpec &family, const ReadSpec &read,
                        const QByteArray &request, const QString &protocolName)
{
    QByteArray padded = padToLength(request, family.featureLength > 0 ? family.featureLength : request.size());
    if (!writeFeatureReport(h, padded)) {
        batteryDiagEvent(protocolName, QStringLiteral("gate-setFeature"), false, -1,
                         QStringLiteral("setFeature failed"), padded);
        return -1;
    }
    const quint8 reportId = padded.isEmpty() ? 0 : static_cast<quint8>(padded.at(0));
    const int length = family.featureLength > 0 ? family.featureLength : padded.size();
    const int attempts = read.waitMs > 0 ? qBound(1, read.maxReads, 4) : 1;
    int answer = -1;
    QByteArray last;
    for (int i = 0; i < attempts && answer < 0; ++i) {
        if (read.waitMs > 0)
            Sleep(static_cast<DWORD>(read.waitMs));
        const QByteArray raw = readFeatureReport(h, reportId, length);
        if (raw.isEmpty() || raw == padded)
            continue;
        last = raw;
        answer = parseGateFrame(read.gate, raw);
    }
    batteryDiagEvent(protocolName, QStringLiteral("gate-getFeature"), answer >= 0, answer,
                     answer == 1 ? QStringLiteral("online") : answer == 0 ? QStringLiteral("offline")
                                                                   : QStringLiteral("gate unanswered"),
                     padded, last);
    return answer;
}

bool sendPrelude(HANDLE h, const FamilySpec &family, const ReadSpec &read, bool transportOutput)
{
    const int length = transportOutput ? family.outputLength : family.featureLength;
    if (length <= 0)
        return false;
    for (const QByteArray &item : read.prelude) {
        const QByteArray padded = padToLength(item, length);
        if (transportOutput) {
            if (!hidWriteReport(h, padded, 500))
                return false;
        } else if (!writeFeatureReport(h, padded)) {
            return false;
        }
    }
    return true;
}

void drainInput(HANDLE h, const FamilySpec &family)
{
    if (family.inputLength <= 0)
        return;
    const int readLength = family.inputLength - (family.inputId == 0 ? 1 : 0);
    if (readLength <= 0)
        return;
    for (int i = 0; i < 8; ++i) {
        if (hidReadReport(h, readLength, 30).isEmpty())
            return;
    }
}

ReadAttemptResult runDeclarativeRead(const FamilySpec &family, const ReadSpec &read,
                                     const BatteryProtocols::Context &ctx)
{
    ReadAttemptResult result;
    const QString protocolName = QStringLiteral("family:%1.%2").arg(family.id, read.name);

    if (read.transport == QLatin1String("listen")) {
        HANDLE h = openReadOverlapped(ctx.path);
        bool overlapped = h != INVALID_HANDLE_VALUE;
        if (!overlapped)
            h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("input open failed");
            if (read.linkOnly) {
                result.linkKnown = true;
                result.linkOnline = false;
            }
            batteryDiagEvent(protocolName, QStringLiteral("open"), false, -1, result.note);
            return result;
        }
        StreamPollResult poll = pollInputStream(h, family, read, QByteArray(),
            [&read](const QByteArray &frame) { return parseReadFrame(read, frame); });
        CloseHandle(h);
        const FrameOutcome out = poll.lastResponse.isEmpty()
                ? FrameOutcome() : parseReadFrame(read, poll.lastResponse);
        if (out.linkKnown) {
            result.linkKnown = true;
            result.linkOnline = out.linkOnline;
        }
        batteryDiagEvent(protocolName, QStringLiteral("listen"),
                         poll.state == FrameState::Reading,
                         poll.state == FrameState::Reading ? 0 : -1,
                         poll.state == FrameState::Reading
                           ? (out.linkKnown ? out.note : QStringLiteral("passive battery report"))
                         : poll.state == FrameState::Asleep ? out.note
                         : (poll.note.isEmpty() ? QStringLiteral("no matching input report") : poll.note),
                         QByteArray(), poll.lastResponse);
        if (poll.state == FrameState::Reading) {
            result.battery = out.battery;
            result.charging = out.charging;
            result.chargingKnown = out.chargingKnown;
        } else {
            result.note = poll.note.isEmpty() ? QStringLiteral("no matching input report") : poll.note;
        }
        return result;
    }

    const bool isFeature = read.transport == QLatin1String("feature");
    const bool isControl = read.transport == QLatin1String("control");
    HANDLE h = isFeature ? openHidIo(ctx.path) : openHidTransport(ctx.path);
    if (h == INVALID_HANDLE_VALUE) {
        result.note = QStringLiteral("open failed");
        if (read.linkOnly) {
            result.linkKnown = true;
            result.linkOnline = false;
        }
        batteryDiagEvent(protocolName, QStringLiteral("open"), false, -1, result.note);
        return result;
    }

    const QString vidpid = QStringLiteral("%1:%2")
            .arg(ctx.vendorId, 4, 16, QLatin1Char('0'))
            .arg(ctx.productId, 4, 16, QLatin1Char('0'))
            .toUpper();
    bool allowControlFallback = false;
    for (const QString &item : read.controlFallback) {
        if (item.compare(vidpid, Qt::CaseInsensitive) == 0) {
            allowControlFallback = true;
            break;
        }
    }

    auto ask = [&]() {
        if (isFeature)
            return exchangeFeatureRead(h, family, read, read.request, protocolName);
        return exchangeOutputRead(h, family, read, read.request, protocolName,
                                  allowControlFallback, isControl);
    };

    bool proceed = true;
    if (read.gate.present) {
        const int answer = isFeature
                ? exchangeFeatureGate(h, family, read, read.gate.request, protocolName)
                : exchangeOutputGate(h, family, read, read.gate.request, protocolName);
        if (answer == 0) {
            result.note = QStringLiteral("gate says offline/asleep");
            proceed = false;
        } else if (answer < 0) {
            result.note = QStringLiteral("gate unanswered");
            proceed = false;
        }
    }

    if (proceed) {
        result = ask();
        if (result.battery < 0 && result.note.contains(QStringLiteral("asleep"))
                && !read.prelude.isEmpty() && !read.gate.present) {
            if (sendPrelude(h, family, read, !isFeature)) {
                if (read.preludeDelayMs > 0)
                    Sleep(static_cast<DWORD>(read.preludeDelayMs));
                if (!isFeature)
                    drainInput(h, family);
                result = ask();
            }
        }
        if (read.linkOnly && !result.linkKnown) {
            result.linkKnown = true;
            result.linkOnline = false;
            if (result.note.isEmpty())
                result.note = QStringLiteral("link offline");
        }
    }

    CloseHandle(h);
    return result;
}

class StandardHidAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("standard-hid"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.featureReportLength >= 2;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(ctx.path.utf16()), 0,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return result;
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps;
            ZeroMemory(&caps, sizeof(caps));
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS) {
                const int level = readStandardHidBattery(ctx.path, pp, caps);
                if (level >= 0) {
                    result.battery = level;
                    result.protocol = name();
                }
            }
            HidD_FreePreparsedData(pp);
        }
        CloseHandle(h);
        return result;
    }
};

class RazerAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("razer"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x1532 && ctx.featureReportLength == 91
                && razerTransactionId(ctx.productId, ctx.productName) >= 0;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        const int tid = razerTransactionId(ctx.productId, ctx.productName);
        if (tid < 0)
            return result;
        result.battery = readRazerBattery(ctx.path, static_cast<quint8>(tid), ctx.productId);
        return result;
    }
};

class SinoWealthAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("sinowealth"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && isSinoWealthBatteryTarget(ctx.vendorId, ctx.productId)
                && ctx.featureReportLength == 520
                && ctx.usagePage == 0xFF00 && ctx.usage == 0x0001;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.battery = readSinoWealthBattery(ctx.path);
        return result;
    }
};

class Receiver24GAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("receiver-2.4g"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x3554 && ctx.productId == 0xFA09
                && (ctx.usagePage == 0xFF02 || ctx.usagePage == 0xFF04)
                && ctx.usage == 0x0002
                && ctx.inputReportLength == 20 && ctx.outputReportLength == 20;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.battery = readReceiverBattery(ctx.path);
        return result;
    }
};

class DeclarativeFamilyAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("declarative-families"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth)
            return false;
        for (const FamilySpec &family : familySpecs()) {
            if (familyMatches(family, ctx))
                return true;
        }
        return false;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        for (const FamilySpec &family : familySpecs()) {
            if (!familyMatches(family, ctx))
                continue;
            result.protocol = QStringLiteral("family:%1").arg(family.id);
            result.suggestedType = familySuggestedType(family, ctx.vendorId, ctx.productId);
            batteryDiagEvent(result.protocol, QStringLiteral("match"), true, 0,
                             QStringLiteral("family=%1 kind=%2 reads=%3")
                             .arg(family.id, result.suggestedType).arg(family.reads.size()));
            bool linkKnown = false;
            bool linkOnline = false;
            QString lastNote;
            for (const ReadSpec &read : family.reads) {
                const ReadAttemptResult attempt = runDeclarativeRead(family, read, ctx);
                if (attempt.linkKnown) {
                    linkKnown = true;
                    linkOnline = attempt.linkOnline;
                }
                if (attempt.battery >= 0) {
                    result.battery = attempt.battery;
                    result.charging = attempt.charging;
                    result.chargingKnown = attempt.chargingKnown;
                    result.onlineKnown = linkKnown;
                    result.online = linkOnline;
                    result.note.clear();
                    return result;
                }
                if (!attempt.note.isEmpty())
                    lastNote = attempt.note;
            }
            result.onlineKnown = linkKnown;
            result.online = linkOnline;
            result.note = lastNote;
            return result;
        }
        return result;
    }
};


// ============ Valkyrie VK 鼠标（374A:A3xx）Feature 03 只读电量 ============

QByteArray valkyrieBatteryRequest()
{
    QByteArray request(64, '\0');
    request[0] = static_cast<char>(0x03);
    request[1] = static_cast<char>(0x22);
    request[2] = static_cast<char>(0x50);
    request[4] = static_cast<char>(0x02);
    request[5] = static_cast<char>(0x4F);
    request[6] = static_cast<char>(0x81);
    return request;
}

class ValkyrieAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("valkyrie"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x374A || ctx.featureReportLength != 64)
            return false;
        switch (ctx.productId) {
        case 0xA301: case 0xA302: case 0xA304: case 0xA305:
        case 0xA307: case 0xA308: case 0xA312: case 0xA313:
        case 0xA315: case 0xA316: case 0xA324: case 0xA325: case 0xA327:
            break;
        default:
            return false;
        }
        return (ctx.usagePage == 0xFF00 || ctx.usagePage == 0xFF06) && ctx.usage == 0x0001;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        result.suggestedConnection = QStringLiteral("2.4G");

        HANDLE h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("CreateFile failed");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("open"), false, -1, result.note);
            return result;
        }

        const QByteArray request = valkyrieBatteryRequest();
        const bool sent = HidD_SetFeature(h, const_cast<char *>(request.constData()),
                                          static_cast<ULONG>(request.size())) != FALSE;
        batteryDiagEvent(result.protocol, QStringLiteral("setFeature"), sent, sent ? 0 : -1,
                         QStringLiteral("Feature 03 GetMouseData len=64"), request);
        if (!sent) {
            result.note = QStringLiteral("setFeature failed");
            result.offline = true;
            CloseHandle(h);
            return result;
        }
        Sleep(100);

        QByteArray buffer(64, '\0');
        buffer[0] = static_cast<char>(0x03);
        const bool got = HidD_GetFeature(h, buffer.data(), static_cast<ULONG>(buffer.size())) != FALSE;
        CloseHandle(h);
        if (!got) {
            result.note = QStringLiteral("getFeature failed");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("getFeature"), false, -1, result.note);
            return result;
        }

        // 硬件实际可能回 16 字节帧（其余补零），也接受完整的 64 字节布局
        int frameLength = buffer.size();
        if (buffer.size() >= 5) {
            const int declared = 5 + static_cast<quint8>(buffer.at(3));
            if (declared == 16 || declared == 64) {
                bool trailingZero = true;
                for (int i = declared; i < buffer.size(); ++i) {
                    if (buffer.at(i) != '\0') {
                        trailingZero = false;
                        break;
                    }
                }
                if (trailingZero)
                    frameLength = declared;
            }
        }
        const bool sameAsRequest = frameLength == 64 && buffer.left(64) == request;
        const quint8 header2 = static_cast<quint8>(buffer.at(2));
        const quint8 block = static_cast<quint8>(buffer.at(4));
        const quint8 header3 = static_cast<quint8>(buffer.at(3));
        const quint8 echo = static_cast<quint8>(buffer.at(1));
        const bool statusFrame = frameLength <= 5 && static_cast<quint8>(buffer.at(0)) == 0x03
                && header2 != 0;
        bool valid = false;
        int level = -1;
        bool charging = false;
        QByteArray reply = buffer.left(frameLength);
        if ((frameLength == 16 || frameLength == 64)
                && static_cast<quint8>(buffer.at(0)) == 0x03
                && echo == 0x50 && header2 == 0x00
                && header3 == frameLength - 5 && block == 0x02
                && !sameAsRequest) {
            const quint8 value = static_cast<quint8>(buffer.at(6));
            level = value & 0x7F;
            charging = (value & 0x80) != 0;
            valid = level <= 100 && !(level == 0 && !charging);
        }
        batteryDiagEvent(result.protocol, QStringLiteral("getFeature"), valid, valid ? level : -1,
                         valid ? QStringLiteral("battery block ok len=%1 level=%2 charging=%3")
                                 .arg(frameLength).arg(level).arg(charging)
                         : statusFrame ? QStringLiteral("device returned status frame (offline/asleep)")
                                       : QStringLiteral("invalid battery reply len=%1").arg(frameLength),
                         QByteArray(), reply);
        if (valid) {
            result.battery = level;
            result.charging = charging;
            result.chargingKnown = true;
        } else {
            result.note = statusFrame ? QStringLiteral("status frame/offline")
                                      : QStringLiteral("invalid battery reply");
            result.offline = true;
        }
        return result;
    }
};

// ============ HyperX Cloud III / Cloud II Core Wireless（03F0） ============

class HyperXCloud3Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("hyperx-cloud3"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x03F0
                || ctx.usagePage != 0xFF13 || ctx.usage != 0x0001)
            return false;
        switch (ctx.productId) {
        case 0x05B7: case 0x0C9D: case 0x0FCC:
        case 0x069F: case 0x0795: case 0x0995:
            break;
        default:
            return false;
        }
        return ctx.outputReportLength == 62 && ctx.inputReportLength == 62;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("headset");
        result.suggestedConnection = QStringLiteral("2.4G");

        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE)
            h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("open"), false, -1, result.note);
            return result;
        }

        // 丢弃上次残留输入帧
        for (int i = 0; i < 8; ++i) {
            if (hidReadReport(h, 64, 30).isEmpty())
                break;
        }

        QByteArray packet(62, '\0');
        packet[0] = static_cast<char>(0x66);
        packet[1] = static_cast<char>(0x89);
        bool sent = hidWriteReport(h, packet, 500);
        if (!sent) {
            sent = HidD_SetFeature(h, packet.data(), static_cast<ULONG>(packet.size())) != FALSE;
            batteryDiagEvent(result.protocol, QStringLiteral("write"), sent, sent ? 0 : -1,
                             sent ? QStringLiteral("output write failed; feature fallback accepted")
                                  : QStringLiteral("write and feature fallback failed"),
                             packet);
        } else {
            batteryDiagEvent(result.protocol, QStringLiteral("write"), true, 0,
                             QStringLiteral("cmd=0x66:0x89 output report len=62"), packet);
        }
        if (!sent) {
            result.note = QStringLiteral("write failed");
            result.offline = true;
            CloseHandle(h);
            return result;
        }
        Sleep(100);

        bool explicitOffline = false;
        bool valid = false;
        int level = -1;
        QByteArray lastFrame;
        int emptyReads = 0;
        for (int attempt = 0; attempt < 16; ++attempt) {
            const QByteArray raw = hidReadReport(h, 64, 200);
            if (raw.isEmpty()) {
                if (++emptyReads >= 4)
                    break;
                continue;
            }
            emptyReads = 0;
            lastFrame = raw;
            if (raw.size() > 1
                    && static_cast<quint8>(raw.at(0)) == 0x66
                    && (static_cast<quint8>(raw.at(1)) == 0x89
                        || static_cast<quint8>(raw.at(1)) == 0x0D)) {
                if (raw.size() > 3
                        && static_cast<quint8>(raw.at(2)) == 0x00
                        && static_cast<quint8>(raw.at(3)) == 0x00) {
                    explicitOffline = true;
                    continue;
                }
                if (raw.size() > 4) {
                    const int value = static_cast<quint8>(raw.at(4));
                    if (value >= 0 && value <= 100) {
                        level = value;
                        valid = true;
                        break;
                    }
                }
            }
        }
        if (valid) {
            result.battery = level;
            batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                             QStringLiteral("battery reply 0x66 cmd=0x89"), packet, lastFrame);
        } else {
            result.note = explicitOffline ? QStringLiteral("explicit offline echo 66 89 00 00")
                                          : QStringLiteral("no valid battery reply");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("read"), false, -1, result.note,
                             packet, lastFrame);
        }
        CloseHandle(h);
        return result;
    }
};

// ============ AULA F-NB98 / 05AC:024F Sonix 2.4G 接收器 ============

QSet<QString> aulaKeyboardProducts()
{
    return QSet<QString>{
        QStringLiteral("F108Pro Dongle"),
        QStringLiteral("2.4G Dongle"),
        QStringLiteral("F108Pro Dongle"),
        QStringLiteral("VK99Pro Wireless Receiver"),
        QStringLiteral("VK 75 Wireless Receiver"),
        QStringLiteral("VK-87 Wireless Receiver"),
        QStringLiteral("LT95PRO-2.4G"),
        QStringLiteral("LT75PRO-2.4G"),
        QStringLiteral("PD100M 2.4G"),
        QStringLiteral("T88-2.4G"),
        QStringLiteral("KB98 Dongle"),
        QStringLiteral("2.4G Wireless Keyboard"),
        QStringLiteral("GS3104T-PRO 2.4G"),
        QStringLiteral("GS3108T-PRO 2.4G"),
        QStringLiteral("GS3075T 2.4G")
    };
}

QString aulaKeyboardName(const QString &product)
{
    if (product == QLatin1String("F108Pro Dongle"))
        return QStringLiteral("AULA F108 Pro");
    if (product == QLatin1String("VK99Pro Wireless Receiver"))
        return QStringLiteral("瓦尔基里 VK99 Pro");
    if (product == QLatin1String("VK 75 Wireless Receiver"))
        return QStringLiteral("瓦尔基里 VK75");
    if (product == QLatin1String("VK-87 Wireless Receiver"))
        return QStringLiteral("瓦尔基里 VK-87");
    if (product == QLatin1String("LT95PRO-2.4G"))
        return QStringLiteral("狼途 LT95 Pro");
    if (product == QLatin1String("LT75PRO-2.4G"))
        return QStringLiteral("狼途 LT75 Pro");
    if (product == QLatin1String("T88-2.4G"))
        return QStringLiteral("狼途 T88");
    if (product == QLatin1String("KB98 Dongle"))
        return QStringLiteral("狼蛛 F-NB98");
    if (product == QLatin1String("2.4G Wireless Keyboard")
            || product == QLatin1String("2.4G Dongle")) {
        return QStringLiteral("2.4G 无线键盘（05AC:024F）");
    }
    if (product == QLatin1String("GS3104T-PRO 2.4G"))
        return QStringLiteral("GANSS GS3104T-PRO");
    if (product == QLatin1String("GS3108T-PRO 2.4G"))
        return QStringLiteral("GANSS GS3108T-PRO");
    if (product == QLatin1String("GS3075T 2.4G"))
        return QStringLiteral("GANSS GS3075T");
    return product;
}

class AulaKeyboardAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("aula-keyboard"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x05AC && ctx.productId == 0x024F
                && aulaKeyboardProducts().contains(ctx.productName)
                && ctx.usagePage == 0xFF60 && ctx.usage == 0x0061
                && ctx.interfaceNumber == 3
                && ctx.inputReportLength == 33 && ctx.outputReportLength == 33;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("keyboard");
        result.suggestedConnection = QStringLiteral("2.4G");
        result.suggestedName = aulaKeyboardName(ctx.productName);

        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            result.offline = true;
            batteryDiagEvent(result.protocol, QStringLiteral("open"), false, -1, result.note);
            return result;
        }

        // Primary Sonix/HFD request: 00 20 01 .. 21 (33B write, 32B read without ID)
        QByteArray request(33, '\0');
        request[0] = static_cast<char>(0x00);
        request[1] = static_cast<char>(0x20);
        request[2] = static_cast<char>(0x01);
        request[32] = static_cast<char>(0x21);

        bool gotReply = false;
        int level = -1;
        QByteArray lastFrame;
        if (hidWriteReport(h, request, 500)) {
            batteryDiagEvent(result.protocol, QStringLiteral("write"), true, 0,
                             QStringLiteral("cmd=00 20 01 ... 21 len=33"), request);
            const ULONGLONG deadline = GetTickCount64() + 800;
            while (GetTickCount64() < deadline) {
                const int remaining = static_cast<int>(deadline - GetTickCount64());
                const QByteArray reply = hidReadReport(h, 32, qBound(1, remaining, 200));
                if (reply.isEmpty())
                    break;
                lastFrame = reply;
                if (reply.size() == 32
                        && static_cast<quint8>(reply.at(0)) == 0x20
                        && static_cast<quint8>(reply.at(1)) == 0x01
                        && static_cast<quint8>(reply.at(2)) == 0x00) {
                    quint8 checksum = 0;
                    for (int i = 0; i < 31; ++i)
                        checksum = static_cast<quint8>(checksum + static_cast<quint8>(reply.at(i)));
                    const int value = static_cast<quint8>(reply.at(3));
                    if (value >= 1 && value <= 100
                            && static_cast<quint8>(reply.at(31)) == checksum) {
                        gotReply = true;
                        level = value;
                        break;
                    }
                }
            }
        } else {
            batteryDiagEvent(result.protocol, QStringLiteral("write"), false, -1,
                             QStringLiteral("output write failed"), request);
        }

        if (gotReply) {
            batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                             QStringLiteral("Sonix battery reply"), request, lastFrame);
        } else {
            // Read-only AA 10 18 00 fallback for compatible Sonix/HFD receivers
            QByteArray fallback(33, '\0');
            fallback[0] = static_cast<char>(0x00);
            fallback[1] = static_cast<char>(0xAA);
            fallback[2] = static_cast<char>(0x10);
            fallback[3] = static_cast<char>(0x18);
            fallback[4] = static_cast<char>(0x00);
            if (hidWriteReport(h, fallback, 500)) {
                batteryDiagEvent(result.protocol, QStringLiteral("write"), true, 0,
                                 QStringLiteral("fallback cmd=00 AA 10 18 00 len=33"), fallback);
                const ULONGLONG deadline = GetTickCount64() + 500;
                while (GetTickCount64() < deadline) {
                    const int remaining = static_cast<int>(deadline - GetTickCount64());
                    const QByteArray reply = hidReadReport(h, 32, qBound(1, remaining, 200));
                    if (reply.isEmpty())
                        break;
                    lastFrame = reply;
                    if (reply.size() == 32
                            && static_cast<quint8>(reply.at(0)) == 0x55
                            && static_cast<quint8>(reply.at(1)) == 0x10
                            && static_cast<quint8>(reply.at(2)) == 0x18
                            && static_cast<quint8>(reply.at(3)) == 0x00) {
                        const int value = static_cast<quint8>(reply.at(25));
                        if (value >= 1 && value <= 100) {
                            gotReply = true;
                            level = value;
                            break;
                        }
                    }
                }
            } else {
                batteryDiagEvent(result.protocol, QStringLiteral("write"), false, -1,
                                 QStringLiteral("fallback write failed"), fallback);
            }
            if (gotReply) {
                batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                                 QStringLiteral("AA 10 18 00 fallback reply"), fallback, lastFrame);
            } else {
                result.note = QStringLiteral("no valid battery reply");
                result.offline = true;
                batteryDiagEvent(result.protocol, QStringLiteral("read"), false, -1, result.note,
                                 request, lastFrame);
            }
        }

        CloseHandle(h);
        if (gotReply) {
            result.battery = level;
            result.offline = false;
        }
        return result;
    }
};

quint8 mdByte(const QByteArray &data, int index)
{
    return index >= 0 && index < data.size() ? static_cast<quint8>(data.at(index)) : 0;
}

bool mdSumOk(const QByteArray &data, int length, quint8 expected)
{
    if (data.size() < length)
        return false;
    int sum = 0;
    for (int i = 0; i < length; ++i)
        sum += static_cast<quint8>(data.at(i));
    return (sum & 0xFF) == expected;
}

void mdDrainInput(HANDLE h, int readSize, int attempts = 16)
{
    if (readSize <= 0)
        return;
    for (int i = 0; i < attempts; ++i) {
        if (hidReadReport(h, readSize, 1).isEmpty())
            break;
    }
}

template <typename Pred>
QByteArray mdOutputExchange(HANDLE h, const QByteArray &request, int readSize,
                            int timeoutMs, int maxReads, Pred accept)
{
    if (!hidWriteReport(h, request, 500))
        return QByteArray();
    const ULONGLONG deadline = GetTickCount64() + static_cast<ULONGLONG>(qMax(1, timeoutMs));
    for (int i = 0; i < maxReads && GetTickCount64() < deadline; ++i) {
        const int remaining = qMax(1, static_cast<int>(deadline - GetTickCount64()));
        const QByteArray reply = hidReadReport(h, readSize, qMin(remaining, 100));
        if (reply.isEmpty())
            continue;
        if (accept(reply))
            return reply;
    }
    return QByteArray();
}

QByteArray mdFeatureGet(HANDLE h, quint8 reportId, int length)
{
    QByteArray buffer(length, '\0');
    buffer[0] = static_cast<char>(reportId);
    if (!HidD_GetFeature(h, buffer.data(), static_cast<ULONG>(buffer.size())))
        return QByteArray();
    return buffer;
}

template <typename Pred>
QByteArray mdFeatureExchange(HANDLE h, const QByteArray &request, int readLength,
                             int attempts, int delayMs, Pred accept)
{
    if (!HidD_SetFeature(h, const_cast<char *>(request.constData()),
                         static_cast<ULONG>(request.size())))
        return QByteArray();
    const quint8 reportId = request.isEmpty() ? 0 : mdByte(request, 0);
    for (int i = 0; i < attempts; ++i) {
        if (delayMs > 0)
            Sleep(static_cast<DWORD>(delayMs));
        const QByteArray reply = mdFeatureGet(h, reportId, readLength);
        if (!reply.isEmpty() && accept(reply))
            return reply;
    }
    return QByteArray();
}

// COMPX 17 字节查询（ATK / VXE / 前行者 / LAMZU Crystal 等共享）
class CompxAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("compx"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.usagePage >= 0xFF02 && ctx.usagePage <= 0xFF06
                && ctx.usage == 0x0002 && ctx.inputReportLength == 17
                && ctx.outputReportLength == 17;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(17, '\0');
        request[0] = static_cast<char>(0x08);
        request[1] = static_cast<char>(0x04);
        request[16] = static_cast<char>(0x49);
        mdDrainInput(h, 17);
        const QByteArray reply = mdOutputExchange(h, request, 17, 1000, 20,
            [&request](const QByteArray &b) {
                return b.size() >= 17 && mdByte(b, 0) == 0x08 && mdByte(b, 1) == 0x04
                        && mdByte(b, 2) != 0xFF && b != request && mdSumOk(b, 17, 0x55);
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid COMPX reply");
            batteryDiagEvent(result.protocol, QStringLiteral("read"), false, -1, result.note, request);
            return result;
        }
        const int level = mdByte(reply, 6);
        if (level > 100) {
            result.note = QStringLiteral("invalid COMPX level");
            return result;
        }
        result.battery = level;
        result.charging = (mdByte(reply, 7) & 0x01) != 0;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("COMPX battery reply"), request, reply);
        return result;
    }
};

// ATK HECHI（373B）0B 13 输出查询
class AtkHechiAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("atk-hechi"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x373B || ctx.usagePage != 0xFFA0
                || ctx.usage != 0x0002 || ctx.inputReportLength < 64 || ctx.outputReportLength < 64)
            return false;
        return ctx.productId == 0x1147 || ctx.productId == 0x1148 || ctx.productId == 0x1196;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(64, '\0');
        request[0] = static_cast<char>(0x0B);
        request[1] = static_cast<char>(0x13);
        const QByteArray reply = mdOutputExchange(h, request, 64, 1200, 20,
            [&request](const QByteArray &b) {
                return b.size() >= 64 && mdByte(b, 0) == 0x0B && mdByte(b, 1) == 0x13
                        && mdByte(b, 3) == 0x00 && b != request && mdByte(b, 18) <= 100;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid HECHI reply");
            return result;
        }
        const int level = mdByte(reply, 18);
        if (level == 0 && mdByte(reply, 17) != 1) {
            result.offline = true;
            result.note = QStringLiteral("HECHI reports asleep/offline");
            return result;
        }
        result.battery = level;
        result.charging = mdByte(reply, 17) == 1;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("HECHI battery reply"), request, reply);
        return result;
    }
};

// 达尔优 A980 PRO：Feature 0A / 65 字节
class DareuA980ProAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("dareu-a980pro"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x260D && ctx.productId == 0x1166
                && ctx.usagePage == 0x000C && ctx.usage == 0x0001
                && ctx.interfaceNumber == 1 && ctx.featureReportLength >= 65;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(65, '\0');
        request[0] = static_cast<char>(0x0A);
        request[2] = static_cast<char>(0x03);
        request[3] = static_cast<char>(0x07);
        request[4] = static_cast<char>(0x80);
        const QByteArray reply = mdFeatureExchange(h, request, 65, 20, 10,
            [&request](const QByteArray &b) {
                if (b.size() < 65 || mdByte(b, 0) != 0x0A || mdByte(b, 3) != 0x07
                        || mdByte(b, 4) != 0x80 || (mdByte(b, 1) & 0xF0) != 0 || b == request)
                    return false;
                const quint8 status = mdByte(b, 1) & 0x0F;
                return status == 2 && mdByte(b, 7) <= 2 && mdByte(b, 8) >= 1 && mdByte(b, 8) <= 100;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid A980 PRO reply");
            return result;
        }
        result.battery = mdByte(reply, 8);
        const quint8 charge = mdByte(reply, 7);
        result.charging = charge == 1 || charge == 2;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("A980 PRO battery reply"), request, reply);
        return result;
    }
};

// Ninjutso Sora V2（1915:AE1C / AE8A / AE8C / 有线 AE11–AE16）Feature 5 / 32 字节
class SoraV2Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("ninjutso-sora"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x1915 || ctx.usagePage != 0xFFA0
                || ctx.usage != 0x0001 || ctx.featureReportLength < 32)
            return false;
        switch (ctx.productId) {
        case 0xAE1C: case 0xAE8A: case 0xAE8C:
        case 0xAE11: case 0xAE12: case 0xAE13:
        case 0xAE14: case 0xAE15: case 0xAE16:
            return true;
        default:
            return false;
        }
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        result.suggestedName = (ctx.productId == 0xAE8A || ctx.productId == 0xAE8C)
                ? QStringLiteral("Ninjutso Sora V2 8K") : QStringLiteral("Ninjutso Sora V2");
        HANDLE h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(32, '\0');
        request[0] = static_cast<char>(0x05);
        request[1] = static_cast<char>(0x15);
        request[4] = static_cast<char>(0x01);
        const QByteArray reply = mdFeatureExchange(h, request, 32, 4, 30,
            [&request](const QByteArray &b) {
                return b.size() >= 32 && mdByte(b, 0) == 0x05 && mdByte(b, 1) == 0x15
                        && b != request && mdByte(b, 12) <= 1;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid Sora V2 reply");
            return result;
        }
        const int level = mdByte(reply, 9);
        const bool full = mdByte(reply, 11) == 1;
        if (!full && level == 0) {
            result.offline = true;
            result.note = QStringLiteral("Sora V2 reports asleep/offline");
            return result;
        }
        result.battery = full ? 100 : level;
        result.charging = mdByte(reply, 10) == 1;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("Sora V2 battery reply"), request, reply);
        return result;
    }
};

// VAXEE Feature 14 / 64 字节
class VaxeeAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("vaxee"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x3057 || ctx.usagePage != 0xFF05
                || ctx.usage != 0x0001 || ctx.featureReportLength < 6)
            return false;
        return ctx.productId >= 0x1003 && ctx.productId <= 0x1015;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(64, '\0');
        request[0] = static_cast<char>(0x0E);
        request[1] = static_cast<char>(0xA5);
        request[2] = static_cast<char>(0x0B);
        request[3] = static_cast<char>(0x01);
        request[4] = static_cast<char>(0x01);
        const QByteArray reply = mdFeatureExchange(h, request, 64, 8, 100,
            [&request](const QByteArray &b) {
                return b.size() >= 6 && mdByte(b, 0) == 0x0E && mdByte(b, 1) == 0xA5
                        && mdByte(b, 2) == 0x0B && mdByte(b, 4) == 0x01
                        && mdByte(b, 5) <= 20 && b != request;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid VAXEE reply");
            return result;
        }
        result.battery = mdByte(reply, 5) * 5;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("VAXEE battery reply"), request, reply);
        return result;
    }
};

// ZYNOO GP1：17 字节输出查询
class ZynooGp1Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("zynoo-gp1"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x3886 || ctx.usagePage != 0xFF80
                || ctx.usage != 0x0001)
            return false;
        switch (ctx.productId) {
        case 0xCA02: case 0xCA03: case 0xCA04: case 0xCB9E: case 0xCB9F:
            return true;
        default:
            return false;
        }
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(17, '\0');
        request[0] = static_cast<char>(0x00);
        request[1] = static_cast<char>(0x9A);
        request[4] = static_cast<char>(0x08);
        QByteArray reply = mdOutputExchange(h, request, 17, 1200, 20,
            [&request](const QByteArray &b) {
                QByteArray body = b;
                if (body.size() == 17 && mdByte(body, 0) == 0)
                    body = body.mid(1);
                return body.size() >= 16 && mdByte(body, 0) == 0x9A
                        && mdByte(body, 1) == 0x00 && mdByte(body, 2) == 0x00
                        && body != request.mid(1);
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid ZYNOO reply");
            return result;
        }
        if (reply.size() == 17 && mdByte(reply, 0) == 0)
            reply = reply.mid(1);
        if (mdByte(reply, 11) == 0) {
            result.offline = true;
            result.note = QStringLiteral("ZYNOO reports asleep");
            return result;
        }
        const quint8 value = mdByte(reply, 10);
        result.battery = value & 0x7F;
        result.charging = (value & 0x80) != 0;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("ZYNOO battery reply"), request, reply);
        return result;
    }
};

// 万灵花兽魔方版：输出 Report 04 / 64 字节，CRC16-0xA001
class WlmouseCubeAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("wlmouse-cube"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x36A7
                && (ctx.productId == 0xA887 || ctx.productId == 0xA888)
                && ctx.usagePage == 0xFF1C && ctx.usage == 0x0092
                && ctx.inputReportLength == 64 && ctx.outputReportLength == 64;
    }

    static QByteArray buildRequest()
    {
        QByteArray p(64, '\0');
        p[0] = static_cast<char>(0x04);
        p[3] = static_cast<char>(0x1A);
        p[4] = static_cast<char>(0x06);
        quint16 crc = 0xFFFF;
        for (int i = 3; i < 32; ++i) {
            crc ^= static_cast<quint8>(p.at(i));
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc & 1) ? static_cast<quint16>((crc >> 1) ^ 0xA001) : static_cast<quint16>(crc >> 1);
        }
        p[1] = static_cast<char>(crc & 0xFF);
        p[2] = static_cast<char>((crc >> 8) & 0xFF);
        return p;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        const QByteArray request = buildRequest();
        mdDrainInput(h, 64);
        const QByteArray reply = mdOutputExchange(h, request, 64, 1500, 24,
            [&request](const QByteArray &b) {
                return b.size() >= 64 && mdByte(b, 0) == 0x04 && mdByte(b, 3) == 0x1A
                        && mdByte(b, 4) == 0x06 && b != request && mdByte(b, 8) <= 100;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid WLmouse Cube reply");
            return result;
        }
        result.battery = mdByte(reply, 8);
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("WLmouse Cube battery reply"), request, reply);
        return result;
    }
};

// WebBrands Feature83（万灵 / LAMZU / KO-ONE / UNIUS / 由刃 / LunaFury）
class WebBrandsFeature83Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("webbrands-feature83"); }

    static int targetFor(quint16 vid, quint16 pid)
    {
        if (vid == 0x36A7) {
            switch (pid) {
            case 0xA867: case 0xA866: case 0xA886: case 0xA885:
            case 0xA869: case 0xA868: case 0xA881: case 0xA880:
            case 0xA884: case 0xA883: case 0xA871: case 0xA870:
            case 0xA861: case 0xA860: case 0xA857: case 0xA856:
            case 0xA882: case 0xA864: case 0xA863: case 0xA859:
            case 0xA873: case 0xA872: case 0xA875: case 0xA874:
            case 0xA879: case 0xA878:
                return 2;
            default:
                break;
            }
        }
        if (vid == 0x373E) {
            switch (pid) {
            case 0x0065: case 0x001C: case 0x001D: case 0x001E:
            case 0x003C: case 0x003D: case 0x009A: case 0x009B:
            case 0x0086: case 0x006B: case 0x0033: case 0x0084:
                return 2;
            case 0x006A: case 0x0032: case 0x0054:
                return 0;
            default:
                break;
            }
        }
        if (vid == 0x37B0) {
            switch (pid) {
            case 0x0015: case 0x0048:
                return 2;
            default:
                break;
            }
        }
        return -1;
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.featureReportLength >= 64
                && targetFor(ctx.vendorId, ctx.productId) >= 0;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        const int target = targetFor(ctx.vendorId, ctx.productId);
        HANDLE h = openHidIo(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(65, '\0');
        request[3] = static_cast<char>(target);
        request[4] = static_cast<char>(0x02);
        request[6] = static_cast<char>(0x83);
        const QByteArray reply = mdFeatureExchange(h, request, 65, 4, 40,
            [&request](const QByteArray &b) {
                return b.size() >= 65 && mdByte(b, 0) == 0x00 && mdByte(b, 1) == 0xA1
                        && mdByte(b, 4) == 0x02 && mdByte(b, 6) == 0x83
                        && mdByte(b, 8) <= 100 && mdByte(b, 7) <= 1 && b != request;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid Feature83 reply");
            return result;
        }
        const int level = mdByte(reply, 8);
        if (level == 0) {
            result.offline = true;
            result.note = QStringLiteral("Feature83 reports zero/offline");
            return result;
        }
        result.battery = level;
        result.charging = mdByte(reply, 7) == 1;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("Feature83 battery reply"), request, reply);
        return result;
    }
};

// Finalmouse ULX / SLX：输出 64 字节命令，cmd 38 直接百分比，cmd 5 电压估算
class FinalmouseAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("finalmouse"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x361D || ctx.usagePage != 0xFF00
                || ctx.outputReportLength < 64)
            return false;
        switch (ctx.productId) {
        case 0x0100: case 0x0300: case 0x0301:
        case 0x0310: case 0x0311:
            return true;
        default:
            return false;
        }
    }

    static int voltagePercent(int mv)
    {
        static const int knots[][2] = {
            { 3000, 0 }, { 3620, 5 }, { 3660, 10 }, { 3740, 25 },
            { 3880, 50 }, { 4170, 75 }, { 4380, 100 }
        };
        if (mv <= knots[0][0])
            return 0;
        if (mv >= knots[6][0])
            return 100;
        for (int i = 0; i < 6; ++i) {
            const int lo = knots[i][0], hi = knots[i + 1][0];
            if (mv >= lo && mv <= hi) {
                const double a = knots[i][1], b = knots[i + 1][1];
                return qRound(a + (b - a) * (mv - lo) / double(hi - lo));
            }
        }
        return 100;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        const quint8 tx = ctx.productId == 0x0100 ? 4 : 1;
        const quint8 rx = ctx.productId == 0x0100 ? 5 : 2;
        auto query = [&](quint8 command, int size, int *valueOut) -> bool {
            QByteArray request(64, '\0');
            request[0] = static_cast<char>(tx);
            request[1] = static_cast<char>(0x02);
            request[2] = static_cast<char>(0x80 | command);
            mdDrainInput(h, 64);
            const QByteArray reply = mdOutputExchange(h, request, 64, 850, 20,
                [&request, rx, command, size](const QByteArray &b) {
                    return b.size() >= size + 4 && mdByte(b, 0) == rx
                            && mdByte(b, 1) == 0x02 && mdByte(b, 2) == command
                            && mdByte(b, 3) == static_cast<quint8>(size) && b != request;
                });
            if (reply.isEmpty())
                return false;
            int value = 0;
            for (int i = 0; i < size; ++i)
                value |= static_cast<int>(mdByte(reply, 4 + i)) << (8 * i);
            *valueOut = value;
            return true;
        };
        int percentValue = -1;
        int raw = 0;
        if (query(38, 1, &raw)) {
            if (raw >= 0 && raw <= 100)
                percentValue = raw;
        }
        if (percentValue < 0 && query(5, 2, &raw)) {
            if (raw >= 2500 && raw <= 4600)
                percentValue = voltagePercent(raw);
        }
        CloseHandle(h);
        if (percentValue < 0) {
            result.note = QStringLiteral("no valid Finalmouse reply");
            return result;
        }
        result.battery = percentValue;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, percentValue,
                         QStringLiteral("Finalmouse battery reply"));
        return result;
    }
};

// 迈从新版 M HUB：输出 64 字节 Report 4D
class MchoseV2Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("mchose-v2"); }

    static bool isReceiverPid(quint16 pid)
    {
        return pid == 0x1014 || pid == 0x1016 || pid == 0x1018
                || pid == 0x101C || pid == 0x101D;
    }

    static QString modelName(quint16 pid)
    {
        switch (pid) {
        case 0x4026: return QStringLiteral("MCHOSE A5 V3 Ultra+");
        case 0x4028: return QStringLiteral("MCHOSE K7 V2 Ultra+");
        case 0x4033: return QStringLiteral("MCHOSE A7 V3 Ultra+");
        case 0x4034: return QStringLiteral("MCHOSE A5 V3 Ultra+(3955)");
        case 0x4037: return QStringLiteral("MCHOSE K5 Pro");
        case 0x4038: return QStringLiteral("MCHOSE K5 Ultra");
        case 0x4040: return QStringLiteral("MCHOSE K5 V2");
        case 0x4035: return QStringLiteral("MCHOSE A5 V3 Pro");
        case 0x403B: return QStringLiteral("MCHOSE K7 V2 Pro");
        case 0x4027: return QStringLiteral("MCHOSE K7 V2 Pro+");
        case 0x403C: return QStringLiteral("MCHOSE K7 V2 Ultra");
        case 0x4030: return QStringLiteral("MCHOSE A7 V3");
        case 0x4031: return QStringLiteral("MCHOSE A7 V3 Pro");
        case 0x4032: return QStringLiteral("MCHOSE A7 V3 Pro+");
        case 0x403D: return QStringLiteral("MCHOSE A7 V3 Ultra");
        case 0x403A: return QStringLiteral("MCHOSE A7 V3-X");
        case 0x403F: return QStringLiteral("MCHOSE S0034");
        case 0x4036: return QStringLiteral("MCHOSE R7 Ultra");
        case 0x402A: return QStringLiteral("MCHOSE V7");
        case 0x403E: return QStringLiteral("MCHOSE V7 Pro");
        case 0x4029: return QStringLiteral("MCHOSE G3 V3");
        case 0x4041: return QStringLiteral("MCHOSE G3 S");
        default: return QString();
        }
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        if (ctx.isBluetooth || ctx.vendorId != 0x3837 || ctx.usagePage != 0xFF01
                || ctx.inputReportLength < 64 || ctx.outputReportLength < 64)
            return false;
        return isReceiverPid(ctx.productId) || !modelName(ctx.productId).isEmpty();
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(64, '\0');
        request[0] = static_cast<char>(0x4D);
        request[1] = static_cast<char>(0x01);
        request[2] = static_cast<char>(0x01);
        request[5] = static_cast<char>(0x09);
        request[8] = static_cast<char>(0x08);
        QByteArray reply;
        for (int attempt = 0; attempt < 2 && reply.isEmpty(); ++attempt) {
            mdDrainInput(h, 64);
            reply = mdOutputExchange(h, request, 64, 750, 20,
                [&request](const QByteArray &b) {
                    if (b.size() < 64 || mdByte(b, 0) != 0x4D || mdByte(b, 4) != 0x00
                            || mdByte(b, 5) != 0x09 || b == request)
                        return false;
                    const int vendor = mdByte(b, 8) | (mdByte(b, 9) << 8);
                    const int product = mdByte(b, 10) | (mdByte(b, 11) << 8);
                    if (vendor != 0x3837 || modelName(static_cast<quint16>(product)).isEmpty())
                        return false;
                    if (product == 0x4041) {
                        if (mdByte(b, 1) != 1 || mdByte(b, 2) != 1 || mdByte(b, 3) < 14
                                || mdByte(b, 3) > 55 || mdByte(b, 6) != 0 || mdByte(b, 7) != 0)
                            return false;
                        quint8 x = 0;
                        for (int i = 2; i < 2 + mdByte(b, 3) && i < b.size(); ++i)
                            x ^= mdByte(b, i);
                        if (x != 0)
                            return false;
                    }
                    return mdByte(b, 19) <= 1 && mdByte(b, 20) <= 100;
                });
        }
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid MCHOSE V2 reply");
            return result;
        }
        const quint16 product = static_cast<quint16>(mdByte(reply, 10) | (mdByte(reply, 11) << 8));
        result.suggestedName = modelName(product);
        result.battery = mdByte(reply, 20);
        result.charging = mdByte(reply, 19) == 1;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("MCHOSE V2 battery reply"));
        return result;
    }
};

// 雷柏被动 Report 07 / 13 字节（0x1413 / 0x1423）
class RapooShortAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("rapoo-short"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x24AE
                && (ctx.productId == 0x1413 || ctx.productId == 0x1423)
                && ctx.interfaceNumber == 1 && ctx.usagePage == 0xFF00
                && ctx.usage == 0x0002 && ctx.inputReportLength == 13;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        const ULONGLONG deadline = GetTickCount64() + 1500;
        QByteArray reply;
        while (GetTickCount64() < deadline) {
            const int remaining = static_cast<int>(deadline - GetTickCount64());
            const QByteArray frame = hidReadReport(h, 13, qMax(1, qMin(remaining, 100)));
            if (frame.size() < 13 || mdByte(frame, 0) != 0x07
                    || (mdByte(frame, 1) & 0x0F) > 2 || mdByte(frame, 7) > 2)
                continue;
            reply = frame;
            break;
        }
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no Rapoo short-report notification");
            return result;
        }
        if (mdByte(reply, 7) == 0) {
            result.offline = true;
            result.note = QStringLiteral("Rapoo reports sleep");
            return result;
        }
        const int level = mdByte(reply, 8);
        if (level > 100) {
            result.note = QStringLiteral("invalid Rapoo level");
            return result;
        }
        result.battery = level;
        result.charging = mdByte(reply, 7) == 2;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("listen"), true, level,
                         QStringLiteral("Rapoo short-report battery"));
        return result;
    }
};

// 罗技统一电池 HID++（FF43:0302，长报告 20 字节）
class LogitechX3Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("logitech-x3"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x046D && ctx.productId == 0xC54F
                && ctx.usagePage == 0xFF43 && ctx.usage == 0x0302
                && ctx.interfaceNumber == 2
                && ctx.inputReportLength >= 20 && ctx.outputReportLength >= 20;
    }

    static QByteArray buildRequest(quint8 feature, quint8 function, quint8 tag)
    {
        QByteArray frame(20, '\0');
        frame[0] = static_cast<char>(0x11);
        frame[1] = static_cast<char>(0x01);
        frame[2] = static_cast<char>(feature);
        frame[3] = static_cast<char>((function << 4) | (tag & 0x0F));
        return frame;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        result.suggestedName = QStringLiteral("Logitech GPW5 Ultra / PRO X3 SUPERSTRIKE");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        quint8 tag = 1;
        auto call = [&](quint8 feature, quint8 function, QByteArray *payload) -> bool {
            const QByteArray request = buildRequest(feature, function, tag);
            tag = static_cast<quint8>(tag % 15 + 1);
            mdDrainInput(h, 20);
            const QByteArray reply = mdOutputExchange(h, request, 20, 1000, 20,
                [&request](const QByteArray &b) {
                    if (b.size() < 8 || mdByte(b, 0) != 0x11 || mdByte(b, 1) != 0x01)
                        return false;
                    if (mdByte(b, 2) == 0x8F || mdByte(b, 2) == 0xFF)
                        return false;
                    return mdByte(b, 2) == mdByte(request, 2) && mdByte(b, 3) == mdByte(request, 3);
                });
            if (reply.isEmpty())
                return false;
            if (payload)
                *payload = reply;
            return true;
        };
        QByteArray discovery;
        int level = -1;
        bool charging = false;
        if (call(0x00, 0x00, &discovery) && discovery.size() >= 5) {
            const quint8 index = mdByte(discovery, 4);
            if (index != 0) {
                QByteArray battery;
                if (call(index, 0x01, &battery) && battery.size() >= 7) {
                    const int value = mdByte(battery, 4);
                    const int state = mdByte(battery, 6);
                    if (value >= 1 && value <= 100 && state <= 4) {
                        level = value;
                        charging = state == 1 || state == 2 || state == 4;
                    }
                }
            }
        }
        CloseHandle(h);
        if (level < 0) {
            result.note = QStringLiteral("no valid Logitech X3 reply");
            return result;
        }
        result.battery = level;
        result.charging = charging;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("Logitech X3 unified battery"));
        return result;
    }
};

// ROG / TUF 常规 00 12 07 输出协议
class RogStandardAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("rog-standard"); }

    static bool supportedPid(quint16 pid)
    {
        switch (pid) {
        case 0x1C69: case 0x1A72: case 0x1A70: case 0x1B0C: case 0x1B0A:
        case 0x197F: case 0x197D: case 0x1A1A: case 0x1A18: case 0x1A94:
        case 0x1A92: case 0x1A68: case 0x1A66: case 0x1979: case 0x1977:
        case 0x19F4: case 0x1A8D: case 0x1AF5: case 0x1AF3: case 0x1C57:
        case 0x1C56:
            return true;
        default:
            return false;
        }
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x0B05 && ctx.interfaceNumber == 0
                && supportedPid(ctx.productId) && ctx.outputReportLength >= 64;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(65, '\0');
        request[0] = static_cast<char>(0x00);
        request[1] = static_cast<char>(0x12);
        request[2] = static_cast<char>(0x07);
        QByteArray reply = mdOutputExchange(h, request, 65, 1000, 16,
            [&request](const QByteArray &b) {
                QByteArray body = b;
                if (body.size() == 65 && mdByte(body, 0) == 0)
                    body = body.mid(1);
                return body.size() >= 10 && mdByte(body, 0) == 0x12 && mdByte(body, 1) == 0x07
                        && body != request.mid(1) && mdByte(body, 4) <= 100;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid ROG reply");
            return result;
        }
        if (reply.size() == 65 && mdByte(reply, 0) == 0)
            reply = reply.mid(1);
        const int level = mdByte(reply, 4);
        const bool charging = mdByte(reply, 9) != 0;
        if (level == 0 && !charging) {
            result.offline = true;
            result.note = QStringLiteral("ROG reports sleep");
            return result;
        }
        result.battery = level;
        result.charging = charging;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("ROG standard battery"));
        return result;
    }
};

// ROG SPEEDNOVA 8K 接收器（0B05:1AD0）
class Rog8kAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("rog-8k"); }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x0B05 && ctx.productId == 0x1AD0
                && ctx.interfaceNumber == 2 && ctx.usagePage == 0xFF01
                && ctx.usage == 0x0001 && ctx.outputReportLength >= 65;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(65, '\0');
        request[0] = static_cast<char>(0x03);
        request[1] = static_cast<char>(0x12);
        request[2] = static_cast<char>(0x07);
        const QByteArray reply = mdOutputExchange(h, request, 65, 1200, 16,
            [&request](const QByteArray &b) {
                return b.size() >= 11 && mdByte(b, 0) == 0x03 && mdByte(b, 1) == 0x12
                        && mdByte(b, 2) == 0x07 && mdByte(b, 3) == 0x00 && mdByte(b, 4) == 0x00
                        && b != request && mdByte(b, 5) <= 100 && mdByte(b, 10) <= 1;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid ROG 8K reply");
            return result;
        }
        const int level = mdByte(reply, 5);
        if (level == 0) {
            result.offline = true;
            result.note = QStringLiteral("ROG 8K reports sleep");
            return result;
        }
        result.battery = level;
        result.charging = mdByte(reply, 10) == 1;
        result.chargingKnown = true;
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                         QStringLiteral("ROG 8K battery"));
        return result;
    }
};

// Pulsar Bibimbap：COMPX 17 字节变体，先 command3 握手再 command4 取电量
class PulsarBibimbapAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("pulsar-bibimbap"); }

    static bool supportedPid(quint16 pid)
    {
        switch (pid) {
        case 0x3414: case 0x3415:
        case 0x3501: case 0x3502: case 0x3503: case 0x3504: case 0x3505:
        case 0x3506: case 0x3507: case 0x3508: case 0x3509: case 0x3510:
        case 0x3511: case 0x3512: case 0x3513: case 0x3514: case 0x3515:
        case 0x3516: case 0x3517: case 0x3518: case 0x3519: case 0x3520:
        case 0x3521: case 0x3522: case 0x3523: case 0x3524: case 0x3525:
        case 0x3526: case 0x3527: case 0x3528: case 0x3529:
        case 0x3601: case 0x3603: case 0x3604: case 0x3605: case 0x3606:
        case 0x3607: case 0x3608: case 0x3609: case 0x3610: case 0x3611:
        case 0x5406: case 0x5407:
        case 0x5501: case 0x5502: case 0x5503: case 0x5504:
        case 0x5601: case 0x5603:
        case 0x7501: case 0x7502: case 0x7503: case 0x7504: case 0x7505:
        case 0x7506: case 0x7507: case 0x7508: case 0x7509: case 0x7510:
        case 0x7601: case 0x7602: case 0x7603: case 0x7604: case 0x7605:
        case 0x9502: case 0x9503: case 0x9601:
        case 0xF004: case 0xF005:
            return true;
        default:
            return false;
        }
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x3710 && supportedPid(ctx.productId)
                && ctx.usagePage == 0xFF02 && ctx.usage == 0x0002
                && ctx.inputReportLength == 17 && ctx.outputReportLength == 17;
    }

    static QByteArray buildRequest(quint8 command, quint8 hold)
    {
        QByteArray b(17, '\0');
        b[0] = static_cast<char>(0x08);
        b[1] = static_cast<char>(command);
        if (command == 3)
            b[6] = static_cast<char>(hold);
        int sum = 0;
        for (int i = 0; i < 16; ++i)
            sum += mdByte(b, i);
        b[16] = static_cast<char>((0x55 - (sum & 0xFF)) & 0xFF);
        return b;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        auto valid = [](const QByteArray &b, const QByteArray &request, quint8 command) {
            return b.size() >= 17 && mdByte(b, 0) == 0x08 && mdByte(b, 1) == command
                    && mdByte(b, 2) == 0x00 && b != request && mdSumOk(b, 17, 0x55);
        };
        const QByteArray handshake = buildRequest(0x03, 0x01);
        mdDrainInput(h, 17);
        QByteArray reply = mdOutputExchange(h, handshake, 17, 600, 12,
            [&](const QByteArray &b) { return valid(b, handshake, 0x03); });
        (void)reply;
        const QByteArray request = buildRequest(0x04, 0x00);
        mdDrainInput(h, 17);
        reply = mdOutputExchange(h, request, 17, 600, 12,
            [&](const QByteArray &b) {
                return valid(b, request, 0x04) && mdByte(b, 6) <= 100 && mdByte(b, 7) <= 1;
            });
        if (!reply.isEmpty()) {
            result.battery = mdByte(reply, 6);
            result.charging = mdByte(reply, 7) == 1;
            result.chargingKnown = true;
            batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                             QStringLiteral("Pulsar Bibimbap battery"), request, reply);
        } else {
            result.note = QStringLiteral("no valid Pulsar reply");
        }
        CloseHandle(h);
        return result;
    }
};

// VGN KC2 接收器（391D:1A20..1A3E）B3 06 -> B4/B6 64 字节
class VgnKc2Adapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("vgn-kc2"); }

    static bool supportedPid(quint16 pid)
    {
        switch (pid) {
        case 0x1A20: case 0x1A21: case 0x1A22: case 0x1A23:
        case 0x1A35: case 0x1A36: case 0x1A3B: case 0x1A3C: case 0x1A3E:
            return true;
        default:
            return false;
        }
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x391D && supportedPid(ctx.productId)
                && ctx.usagePage == 0xFFC1 && ctx.usage == 0x0001
                && ctx.inputReportLength == 64 && ctx.outputReportLength == 64;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.protocol = name();
        result.suggestedType = QStringLiteral("mouse");
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(64, '\0');
        request[0] = static_cast<char>(0xB3);
        request[1] = static_cast<char>(0x06);
        mdDrainInput(h, 64);
        const QByteArray reply = mdOutputExchange(h, request, 64, 800, 16,
            [&request](const QByteArray &b) {
                if (b.size() < 64 || b == request)
                    return false;
                if ((mdByte(b, 0) & 0xFD) == 0xB4 && mdByte(b, 1) == 0x06)
                    return true;
                return mdByte(b, 0) == 0xB6 && mdByte(b, 1) == 0xE2 && mdByte(b, 3) <= 1;
            });
        CloseHandle(h);
        if (reply.isEmpty()) {
            result.note = QStringLiteral("no valid VGN KC2 reply");
            return result;
        }
        if ((mdByte(reply, 0) & 0xFD) == 0xB4 && mdByte(reply, 1) == 0x06) {
            const quint8 value = mdByte(reply, 20);
            const int level = value & 0x7F;
            if (level == 0) {
                result.offline = true;
                result.note = QStringLiteral("VGN KC2 reports asleep");
                return result;
            }
            result.battery = level;
            result.charging = (value & 0x80) != 0;
            result.chargingKnown = true;
        } else {
            if (mdByte(reply, 3) == 0) {
                result.offline = true;
                result.note = QStringLiteral("VGN KC2 receiver reports offline");
                return result;
            }
            result.battery = mdByte(reply, 5);
            result.charging = mdByte(reply, 4) == 1;
            result.chargingKnown = true;
        }
        batteryDiagEvent(result.protocol, QStringLiteral("read"), true, result.battery,
                         QStringLiteral("VGN KC2 battery reply"), request, reply);
        return result;
    }
};

// 寸渊影弑 DARKRIM SHADOW 2.4G 耳机（3654:6901，MI_03 FF02:0002 65 字节）
class DarkrimHeadsetAdapter : public BatteryProtocolAdapter
{
public:
    QString name() const override { return QStringLiteral("darkrim-headset"); }

    static bool processRunning(const wchar_t *exeName)
    {
        const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE)
            return true;
        PROCESSENTRY32W entry;
        ZeroMemory(&entry, sizeof(entry));
        entry.dwSize = sizeof(entry);
        bool running = false;
        if (Process32FirstW(snap, &entry)) {
            do {
                if (QString::fromWCharArray(entry.szExeFile)
                        .compare(QString::fromWCharArray(exeName), Qt::CaseInsensitive) == 0) {
                    running = true;
                    break;
                }
            } while (Process32NextW(snap, &entry));
        }
        CloseHandle(snap);
        return running;
    }

    static quint16 crc16CcittFalse(const QByteArray &data, int length)
    {
        quint16 crc = 0xFFFF;
        for (int i = 0; i < length; ++i) {
            crc ^= static_cast<quint16>(mdByte(data, i) << 8);
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc & 0x8000) ? static_cast<quint16>((crc << 1) ^ 0x1021)
                                     : static_cast<quint16>(crc << 1);
        }
        return crc;
    }

    enum ParseState { Ignore, Reading, Asleep };

    static ParseState parseReply(const QByteArray &raw, int *level, bool *charging)
    {
        QByteArray frame = raw;
        if (frame.size() == 65 && mdByte(frame, 0) == 0x00)
            frame = frame.mid(1);
        else if (frame.size() == 65 && mdByte(frame, 0) == 0xFE)
            frame = frame.left(64);
        if (frame.size() < 16 || mdByte(frame, 0) != 0xFE || mdByte(frame, 2) != 0x11)
            return Ignore;
        const int length = mdByte(frame, 7);
        const int end = 9 + length;
        if (length < 3 || end + 2 > frame.size())
            return Ignore;
        const quint16 expected = static_cast<quint16>((mdByte(frame, end) << 8)
                                                      | mdByte(frame, end + 1));
        if (crc16CcittFalse(frame, end) != expected)
            return Ignore;
        if (mdByte(frame, 9) != 0x01)
            return Ignore;
        const int values = qMin(static_cast<int>(mdByte(frame, 10)), length - 2);
        if (values < 1)
            return Ignore;
        const int cells = qMin(values, 2);
        int minLevel = 101;
        bool anyCharging = false;
        for (int i = 0; i < cells; ++i) {
            const quint8 cell = mdByte(frame, 11 + i);
            const int value = cell & 0x7F;
            if (value >= 1 && value <= 100) {
                minLevel = qMin(minLevel, value);
                anyCharging = anyCharging || ((cell & 0x80) != 0);
            }
        }
        if (minLevel <= 100) {
            *level = minLevel;
            *charging = anyCharging;
            return Reading;
        }
        if (values > 1) {
            bool allZero = true;
            const int zeroCells = qMin(values, 3);
            for (int i = 0; i < zeroCells; ++i) {
                if (mdByte(frame, 11 + i) != 0) {
                    allZero = false;
                    break;
                }
            }
            if (allZero)
                return Asleep;
        }
        return Ignore;
    }

    bool matches(const BatteryProtocols::Context &ctx) const override
    {
        return !ctx.isBluetooth && ctx.vendorId == 0x3654 && ctx.productId == 0x6901
                && ctx.usagePage == 0xFF02 && ctx.usage == 0x0002
                && ctx.interfaceNumber == 3
                && ctx.inputReportLength == 65 && ctx.outputReportLength == 65;
    }

    BatteryProtocols::Result read(const BatteryProtocols::Context &ctx) const override
    {
        BatteryProtocols::Result result;
        result.suggestedType = QStringLiteral("headset");
        result.suggestedName = QStringLiteral("DARKRIM SHADOW");
        result.suggestedConnection = QStringLiteral("2.4G");
        if (processRunning(L"DARKRIM.exe")) {
            result.offline = true;
            result.note = QStringLiteral("DARKRIM.exe running; standing aside");
            return result;
        }
        result.protocol = name();
        HANDLE h = openHidTransport(ctx.path);
        if (h == INVALID_HANDLE_VALUE) {
            result.note = QStringLiteral("open failed");
            return result;
        }
        QByteArray request(65, '\0');
        static const unsigned char body[] = {
            0xFE, 0x00, 0x10, 0x00, 0x02, 0x00, 0x00,
            0x03, 0x00, 0x09, 0x01, 0x00, 0xE2, 0x3C
        };
        for (int i = 0; i < static_cast<int>(sizeof(body)); ++i)
            request[1 + i] = static_cast<char>(body[i]);
        mdDrainInput(h, 65);
        if (!hidWriteReport(h, request, 500)) {
            result.note = QStringLiteral("GetBasicInfo write failed");
            CloseHandle(h);
            return result;
        }
        int level = -1;
        bool charging = false;
        bool asleep = false;
        const ULONGLONG deadline = GetTickCount64() + 1000;
        for (int attempt = 0; attempt < 16 && GetTickCount64() < deadline; ++attempt) {
            const int remaining = static_cast<int>(deadline - GetTickCount64());
            const QByteArray raw = hidReadReport(h, 65, qMax(1, qMin(remaining, 100)));
            if (raw.isEmpty())
                continue;
            const ParseState state = parseReply(raw, &level, &charging);
            if (state == Reading)
                break;
            if (state == Asleep) {
                asleep = true;
                break;
            }
        }
        CloseHandle(h);
        if (asleep) {
            result.offline = true;
            result.note = QStringLiteral("DARKRIM SHADOW reports asleep/unlinked");
            return result;
        }
        if (level >= 0 && level <= 100) {
            result.battery = level;
            result.charging = charging;
            result.chargingKnown = true;
            batteryDiagEvent(result.protocol, QStringLiteral("read"), true, level,
                             QStringLiteral("DARKRIM SHADOW battery reply"), request);
        } else {
            result.note = QStringLiteral("no valid DARKRIM SHADOW reply");
        }
        return result;
    }
};

BatteryProtocolRegistry &BatteryProtocolRegistry::instance()
{
    static BatteryProtocolRegistry registry;
    return registry;
}

BatteryProtocolRegistry::BatteryProtocolRegistry()
{
    registerAdapter(QStringLiteral("standard-hid"), std::make_shared<StandardHidAdapter>());
    registerAdapter(QStringLiteral("valkyrie"), std::make_shared<ValkyrieAdapter>());
    registerAdapter(QStringLiteral("darkrim-headset"), std::make_shared<DarkrimHeadsetAdapter>());
    registerAdapter(QStringLiteral("hyperx-cloud3"), std::make_shared<HyperXCloud3Adapter>());
    registerAdapter(QStringLiteral("aula-keyboard"), std::make_shared<AulaKeyboardAdapter>());
    registerAdapter(QStringLiteral("razer"), std::make_shared<RazerAdapter>());
    registerAdapter(QStringLiteral("sinowealth"), std::make_shared<SinoWealthAdapter>());
    registerAdapter(QStringLiteral("receiver-2.4g"), std::make_shared<Receiver24GAdapter>());
    registerAdapter(QStringLiteral("logitech-hidpp"), std::make_shared<LogitechHidppAdapter>());
    registerAdapter(QStringLiteral("atk-hechi"), std::make_shared<AtkHechiAdapter>());
    registerAdapter(QStringLiteral("dareu-a980pro"), std::make_shared<DareuA980ProAdapter>());
    registerAdapter(QStringLiteral("ninjutso-sora"), std::make_shared<SoraV2Adapter>());
    registerAdapter(QStringLiteral("vaxee"), std::make_shared<VaxeeAdapter>());
    registerAdapter(QStringLiteral("zynoo-gp1"), std::make_shared<ZynooGp1Adapter>());
    registerAdapter(QStringLiteral("wlmouse-cube"), std::make_shared<WlmouseCubeAdapter>());
    registerAdapter(QStringLiteral("webbrands-feature83"), std::make_shared<WebBrandsFeature83Adapter>());
    registerAdapter(QStringLiteral("finalmouse"), std::make_shared<FinalmouseAdapter>());
    registerAdapter(QStringLiteral("mchose-v2"), std::make_shared<MchoseV2Adapter>());
    registerAdapter(QStringLiteral("rapoo-short"), std::make_shared<RapooShortAdapter>());
    registerAdapter(QStringLiteral("logitech-x3"), std::make_shared<LogitechX3Adapter>());
    registerAdapter(QStringLiteral("rog-standard"), std::make_shared<RogStandardAdapter>());
    registerAdapter(QStringLiteral("rog-8k"), std::make_shared<Rog8kAdapter>());
    registerAdapter(QStringLiteral("pulsar-bibimbap"), std::make_shared<PulsarBibimbapAdapter>());
    registerAdapter(QStringLiteral("vgn-kc2"), std::make_shared<VgnKc2Adapter>());
    registerAdapter(QStringLiteral("declarative-families"), std::make_shared<DeclarativeFamilyAdapter>());
    registerAdapter(QStringLiteral("compx"), std::make_shared<CompxAdapter>());
}

void BatteryProtocolRegistry::registerAdapter(const QString &name,
                                              std::shared_ptr<BatteryProtocolAdapter> adapter)
{
    if (!adapter)
        return;
    mAdapters.append(Entry{ name, std::move(adapter) });
}

QStringList BatteryProtocolRegistry::adapterNames() const
{
    QStringList names;
    for (const Entry &entry : mAdapters)
        names.append(entry.name);
    return names;
}

BatteryProtocols::Result BatteryProtocolRegistry::read(const BatteryProtocols::Context &context) const
{
    BatteryProtocols::Result best;
    QStringList notes;
    for (const Entry &entry : mAdapters) {
        if (!entry.adapter->matches(context))
            continue;
        BatteryProtocols::Result result = entry.adapter->read(context);
        if (!result.suggestedType.isEmpty() && best.suggestedType.isEmpty())
            best.suggestedType = result.suggestedType;
        if (!result.suggestedConnection.isEmpty() && best.suggestedConnection.isEmpty())
            best.suggestedConnection = result.suggestedConnection;
        if (!result.suggestedName.isEmpty() && best.suggestedName.isEmpty())
            best.suggestedName = result.suggestedName;
        if (result.offline)
            best.offline = true;
        if (result.onlineKnown) {
            best.onlineKnown = true;
            best.online = result.online;
        }
        if (result.battery >= 0) {
            if (result.protocol.isEmpty())
                result.protocol = entry.name;
            if (!result.onlineKnown && best.onlineKnown) {
                result.onlineKnown = true;
                result.online = best.online;
            }
            return result;
        }
        if (best.protocol.isEmpty() && !result.protocol.isEmpty())
            best.protocol = result.protocol;
        if (!result.note.isEmpty())
            notes.append(result.note);
    }
    if (!notes.isEmpty())
        best.note = notes.join(QStringLiteral("; "));
    return best;
}

} // namespace BatteryProtocols

