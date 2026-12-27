/**
 * @file BatteryMonitor.cpp
 * @brief 电量助手轮询：通过 SetupAPI 枚举 HID 设备并读取电量
 *
 * 读取为只读操作，不修改设备配置。枚举阶段以零访问权限打开接口，
 * 避免与系统键盘/鼠标驱动争用权限导致顶层集合读取失败、类型识别错误。
 * 支持的电量协议：
 *  - 标准 HID 电池字段（0x06/0x20，0x85/0x64）
 *  - Razer 90 字节 Feature 协议（0x07:0x80，OpenRazer 无线型号表）
 *  - SinoWealth 520 字节 Feature 电量查询（MCHOSE G87/G75 有线）
 *  - 2.4G 键盘接收器 3554:FA09 的 0x13/0x4A 只读电量查询
 *  - 蓝牙设备：按 MAC 合并蓝牙 HID 接口并读取 Windows Bluetooth Battery 属性
 * 有线设备无法读取电量时按满电（100%）显示；部分键盘（如 RK R87 Pro 有线模式）
 * 写 520 字节 Feature 通道会干扰灯效，故不主动查询，改走有线满电兜底。
 * 同一物理设备的多个 HID 接口按 ContainerId 合并，设备类型取最小接口号的主集合。
 */

#include "BatteryMonitor.h"
#include "BatteryProtocols.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <cfgmgr32.h>
#include <devpropdef.h>

#include <QByteArray>
#include <QCryptographicHash>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <algorithm>

namespace {

// 设备属性键：{026e516e-b814-414b-83cd-856d6fef4822}, 2
const DEVPROPKEY kPkeyDeviceInterfaceFriendlyName = {
    { 0x026e516e, 0xb814, 0x414b, { 0x83, 0xcd, 0x85, 0x6d, 0x6f, 0xef, 0x48, 0x22 } }, 2
};
// 设备属性键：{8c7ed206-3f8a-4827-b3ab-ae9e1faefc6c}, 2
const DEVPROPKEY kPkeyDeviceContainerId = {
    { 0x8c7ed206, 0x3f8a, 0x4827, { 0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c } }, 2
};
// 设备属性键：DEVPKEY_Device_FriendlyName {a45c254e-df1c-4efd-8020-67d146a850e0}, 14
const DEVPROPKEY kPkeyDeviceFriendlyName = {
    { 0xa45c254e, 0xdf1c, 0x4efd, { 0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0 } }, 14
};
// 设备属性键：DEVPKEY_Bluetooth_Battery {104ea319-6ee2-4701-bd47-8ddbf425bbe5}, 2
const DEVPROPKEY kPkeyBluetoothBattery = {
    { 0x104ea319, 0x6ee2, 0x4701, { 0xbd, 0x47, 0x8d, 0xdb, 0xf4, 0x25, 0xbb, 0xe5 } }, 2
};
// 设备属性键：Bluetooth connection status {83da6326-97a6-4088-9453-a1923f573b29}, 15
const DEVPROPKEY kPkeyBluetoothConnected = {
    { 0x83da6326, 0x97a6, 0x4088, { 0x94, 0x53, 0xa1, 0x92, 0x3f, 0x57, 0x3b, 0x29 } }, 15
};

// ============ 诊断数据采集（仅导出时启用，平时无额外开销） ============

struct DiagnosticRecorder {
    bool active = false;
    ULONGLONG startTick = 0;
    QString currentVidpid;
    QString currentPath;
    int droppedEvents = 0;
    QVariantList interfaces;
    QVariantList events;
    QVariantList candidates;
    QVariantList devices;
    QVariantList bluetoothDevices;
};

DiagnosticRecorder *gDiag = nullptr;

QString sha1Short(const QString &text)
{
    if (text.isEmpty())
        return QString();
    return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha1)
                               .toHex().left(12));
}

QString maskMacAddress(const QString &mac)
{
    const QString upper = mac.toUpper();
    if (upper.size() < 8)
        return upper;
    return upper.left(6) + QStringLiteral("******") + upper.mid(12);
}

// 对路径中的序列号/MAC/实例段脱敏，保留 VID/PID、mi/col 等定位信息
QString sanitizeDevicePath(const QString &path, const QString &serial, const QString &mac)
{
    QString s = path;
    if (!serial.isEmpty() && serial.size() >= 3)
        s.replace(serial, QStringLiteral("serial-") + sha1Short(serial), Qt::CaseInsensitive);
    if (!mac.isEmpty())
        s.replace(mac, maskMacAddress(mac), Qt::CaseInsensitive);

    const int firstHash = s.indexOf(QLatin1Char('#'));
    const int secondHash = firstHash >= 0 ? s.indexOf(QLatin1Char('#'), firstHash + 1) : -1;
    if (secondHash >= 0) {
        int end = s.indexOf(QLatin1Char('{'), secondHash + 1);
        if (end < 0)
            end = s.size();
        QString instance = s.mid(secondHash + 1, end - secondHash - 1);
        while (instance.endsWith(QLatin1Char('#')))
            instance.chop(1);
        if (!instance.isEmpty()) {
            const QString suffix = s.mid(end);
            const bool trailingHash = end > secondHash + 1
                    && s.at(end - 1) == QLatin1Char('#');
            s = s.left(secondHash + 1) + QStringLiteral("inst-") + sha1Short(instance)
                    + (trailingHash ? QStringLiteral("#") : QString()) + suffix;
        }
    }
    return s;
}

QString sanitizeGroupKey(const QString &key)
{
    if (key.startsWith(QStringLiteral("bt:")))
        return QStringLiteral("bt:") + maskMacAddress(key.mid(3));
    if (key.startsWith(QStringLiteral("c:")))
        return QStringLiteral("c:") + sha1Short(key.mid(2));
    const int bar = key.indexOf(QLatin1Char('|'));
    if (bar >= 0)
        return key.left(bar) + QStringLiteral("|serial-") + sha1Short(key.mid(bar + 1));
    return key;
}

QString hexPreview(const QByteArray &data)
{
    if (data.isEmpty())
        return QString();
    const int maxBytes = 48;
    const QByteArray shown = data.size() > maxBytes ? data.left(maxBytes) : data;
    QString hex = QString::fromLatin1(shown.toHex(' ')).toUpper();
    if (data.size() > maxBytes)
        hex += QStringLiteral(" ... (%1 bytes total)").arg(data.size());
    return hex;
}

QString hex16(quint16 value)
{
    return QStringLiteral("0x%1").arg(value, 4, 16, QLatin1Char('0')).toUpper();
}

QVariantList stringListToVariant(const QStringList &list)
{
    QVariantList out;
    for (const QString &item : list)
        out.append(item);
    return out;
}

void diagEvent(const QString &protocol, const QString &stage, bool ok, int result,
               const QString &detail = QString(),
               const QByteArray &request = QByteArray(),
               const QByteArray &response = QByteArray())
{
    if (!gDiag || !gDiag->active)
        return;
    if (gDiag->events.size() >= 1500) {
        ++gDiag->droppedEvents;
        return;
    }

    QVariantMap event;
    event.insert(QStringLiteral("tMs"), static_cast<qint64>(GetTickCount64() - gDiag->startTick));
    event.insert(QStringLiteral("vidpid"), gDiag->currentVidpid);
    event.insert(QStringLiteral("path"), gDiag->currentPath);
    event.insert(QStringLiteral("protocol"), protocol);
    event.insert(QStringLiteral("stage"), stage);
    event.insert(QStringLiteral("ok"), ok);
    event.insert(QStringLiteral("result"), result);
    if (!detail.isEmpty())
        event.insert(QStringLiteral("detail"), detail);
    if (!request.isEmpty())
        event.insert(QStringLiteral("requestHex"), hexPreview(request));
    if (!response.isEmpty())
        event.insert(QStringLiteral("responseHex"), hexPreview(response));
    gDiag->events.append(event);
}

QString hidString(HANDLE h, bool serial)
{
    wchar_t buffer[256] = {0};
    const BOOL ok = serial ? HidD_GetSerialNumberString(h, buffer, sizeof(buffer))
                           : HidD_GetProductString(h, buffer, sizeof(buffer));
    return ok ? QString::fromWCharArray(buffer).trimmed() : QString();
}

bool isGenericName(const QString &name)
{
    const QString lower = name.toLower();
    return lower.contains(QStringLiteral("hid-compliant"))
            || name.contains(QStringLiteral("符合 HID 标准"))
            || lower.contains(QStringLiteral("usb input device"))
            || lower.contains(QStringLiteral("hid keyboard device"))
            || lower.contains(QStringLiteral("hid mouse device"))
            || lower.contains(QStringLiteral("hid system controller"))
            || lower.contains(QStringLiteral("hidi2c device"))
            || lower.contains(QStringLiteral("hid vhf driver"))
            || lower.contains(QStringLiteral("aura led controller"))
            || lower.contains(QStringLiteral("led controller"))
            || lower.contains(QStringLiteral("usb audio"))
            || lower.contains(QStringLiteral("usb composite device"));
}

bool containsAny(const QString &text, const QStringList &keywords)
{
    for (const QString &keyword : keywords) {
        if (text.contains(keyword))
            return true;
    }
    return false;
}

const QStringList &headsetKeywords()
{
    static const QStringList keys = {
        QStringLiteral("headset"), QStringLiteral("headphone"), QStringLiteral("earbud"),
        QStringLiteral("airpods"), QStringLiteral("耳机"), QStringLiteral("audio"),
        QStringLiteral("声卡"), QStringLiteral("音箱"), QStringLiteral("speaker")
    };
    return keys;
}

const QStringList &gamepadKeywords()
{
    static const QStringList keys = {
        QStringLiteral("gamepad"), QStringLiteral("controller"), QStringLiteral("joystick"),
        QStringLiteral("xbox"), QStringLiteral("dualsense"), QStringLiteral("dualshock"),
        QStringLiteral("手柄")
    };
    return keys;
}

const QStringList &mouseKeywords()
{
    static const QStringList keys = { QStringLiteral("mouse"), QStringLiteral("鼠标") };
    return keys;
}

const QStringList &keyboardKeywords()
{
    static const QStringList keys = { QStringLiteral("keyboard"), QStringLiteral("键盘") };
    return keys;
}

bool isAsciiHex(QChar ch)
{
    const ushort u = ch.unicode();
    return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
}

// 蓝牙 HID（含 BLE HOGP 的 {00001812-...} 与经典蓝牙 HID {00001124-...}）接口路径
bool isBluetoothHidPath(const QString &path)
{
    const QString lower = path.toLower();
    return lower.contains(QStringLiteral("00001812-"))
            || lower.contains(QStringLiteral("00001124-"))
            || lower.contains(QStringLiteral("bthenum"))
            || lower.contains(QStringLiteral("bthle"))
            || lower.contains(QStringLiteral("bluetooth"));
}

// 从蓝牙 HID 设备接口路径中提取设备 MAC（优先 &col 前 12 位十六进制）
QString bluetoothMacFromHidPath(const QString &path)
{
    const QString lower = path.toLower();
    const int col = lower.indexOf(QStringLiteral("&col"));
    if (col >= 12) {
        const QString candidate = lower.mid(col - 12, 12);
        bool hex = true;
        for (QChar ch : candidate) {
            if (!isAsciiHex(ch)) {
                hex = false;
                break;
            }
        }
        if (hex)
            return candidate.toUpper();
    }
    const int dev = lower.indexOf(QStringLiteral("dev_"));
    if (dev >= 0 && dev + 16 <= lower.size()) {
        const QString candidate = lower.mid(dev + 4, 12);
        bool hex = true;
        for (QChar ch : candidate) {
            if (!isAsciiHex(ch)) {
                hex = false;
                break;
            }
        }
        if (hex)
            return candidate.toUpper();
    }
    // 无 &col 的集合（如部分 BLE HID 键盘/系统控制接口）：
    // 在第一个 # 之前、跳过前端 GUID 后查找由分隔符包围的 12 位 MAC
    const int hash = lower.indexOf(QLatin1Char('#'));
    const QString head = hash >= 0 ? lower.left(hash) : lower;
    const int guidEnd = head.lastIndexOf(QLatin1Char('}'));
    const QString tail = guidEnd >= 0 ? head.mid(guidEnd + 1) : head;
    for (int i = 0; i + 12 <= tail.size(); ++i) {
        const int before = i - 1;
        const int after = i + 12;
        const bool boundBefore = before < 0 || !isAsciiHex(tail.at(before));
        const bool boundAfter = after >= tail.size() || !isAsciiHex(tail.at(after));
        if (!boundBefore || !boundAfter)
            continue;
        bool hex = true;
        for (int j = i; j < i + 12; ++j) {
            if (!isAsciiHex(tail.at(j))) {
                hex = false;
                break;
            }
        }
        if (hex)
            return tail.mid(i, 12).toUpper();
    }
    return QString();
}

QString bluetoothKindFromName(const QString &name)
{
    const QString lower = name.toLower();
    if (lower.contains(QStringLiteral("headset"))
            || lower.contains(QStringLiteral("headphone"))
            || lower.contains(QStringLiteral("earbud"))
            || lower.contains(QStringLiteral("airpods"))
            || lower.contains(QStringLiteral("buds"))
            || name.contains(QStringLiteral("耳机")))
        return QStringLiteral("headset");
    if (lower.contains(QStringLiteral("gamepad"))
            || lower.contains(QStringLiteral("controller"))
            || lower.contains(QStringLiteral("dualsense"))
            || lower.contains(QStringLiteral("dualshock"))
            || lower.contains(QStringLiteral("xbox"))
            || name.contains(QStringLiteral("手柄")))
        return QStringLiteral("gamepad");
    if (lower.contains(QStringLiteral("mouse")) || name.contains(QStringLiteral("鼠标")))
        return QStringLiteral("mouse");
    if (lower.contains(QStringLiteral("keyboard"))
            || lower.contains(QStringLiteral("kbd"))
            || lower.contains(QStringLiteral("nb98"))
            || lower.startsWith(QStringLiteral("aula-f-"))
            || name.contains(QStringLiteral("键盘")))
        return QStringLiteral("keyboard");
    return QString();
}

// 名称/路径中不含无线关键词、但已确认使用 2.4G 接收器的设备
QString knownConnectionHint(quint16 vendorId, quint16 productId)
{
    if (vendorId == 0x25A7 && productId == 0xFA61)
        return QStringLiteral("2.4G"); // Baseus F02 Mouse 2.4G 接收器
    return QString();
}

QString connectionFromPath(const QString &path, const QString &name)
{
    const QString lowerName = name.toLower();
    if (isBluetoothHidPath(path)
            || lowerName.contains(QStringLiteral("bluetooth"))
            || name.contains(QStringLiteral("蓝牙")))
        return QStringLiteral("蓝牙");
    if (lowerName.contains(QStringLiteral("receiver"))
            || lowerName.contains(QStringLiteral("dongle"))
            || lowerName.contains(QStringLiteral("2.4g"))
            || lowerName.contains(QStringLiteral("wireless"))
            || lowerName.contains(QStringLiteral("lightspeed"))
            || lowerName.contains(QStringLiteral("hyperspeed"))
            || name.contains(QStringLiteral("接收器"))
            || name.contains(QStringLiteral("无线")))
        return QStringLiteral("2.4G");
    return QStringLiteral("有线");
}

// 读取设备接口属性字符串
bool queryInterfaceString(const QString &devicePath, const DEVPROPKEY &key, QString &result)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    const LPCWSTR iface = reinterpret_cast<LPCWSTR>(devicePath.utf16());
    CONFIGRET cr = CM_Get_Device_Interface_PropertyW(iface, &key, &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return false;

    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_Device_Interface_PropertyW(iface, &key, &propType,
                                           reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS || propType != DEVPROP_TYPE_STRING)
        return false;

    const QString value = QString::fromWCharArray(reinterpret_cast<LPCWSTR>(buffer.constData())).trimmed();
    if (value.isEmpty())
        return false;
    result = value;
    return true;
}

// 无效容器标识（全零或系统占位 {00000000-0000-0000-FFFF-FFFFFFFFFFFF}）
bool isValidContainerGuid(const GUID &guid)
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

// 读取物理设备容器标识（同一外设的多个 HID 接口共享同一 ContainerId）
QString queryContainerId(const QString &devicePath)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    const LPCWSTR iface = reinterpret_cast<LPCWSTR>(devicePath.utf16());
    CONFIGRET cr = CM_Get_Device_Interface_PropertyW(iface, &kPkeyDeviceContainerId,
                                                     &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return QString();

    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_Device_Interface_PropertyW(iface, &kPkeyDeviceContainerId, &propType,
                                           reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS)
        return QString();

    if (propType == DEVPROP_TYPE_GUID && bufferSize >= sizeof(GUID)) {
        const GUID guid = *reinterpret_cast<const GUID *>(buffer.constData());
        if (!isValidContainerGuid(guid))
            return QString();
        const QByteArray bytes = QByteArray::fromRawData(reinterpret_cast<const char *>(&guid),
                                                         sizeof(GUID));
        return QString::fromLatin1(bytes.toHex());
    }
    if (propType == DEVPROP_TYPE_STRING)
        return QString::fromWCharArray(reinterpret_cast<LPCWSTR>(buffer.constData())).trimmed();
    return QString();
}

struct BluetoothDeviceInfo {
    QString name;
    int battery = -1;
    bool connected = false;
    bool connectedKnown = false;
    QString kind;
};

QString readDevNodeString(DEVINST devInst, const DEVPROPKEY &key)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    CONFIGRET cr = CM_Get_DevNode_PropertyW(devInst, &key, &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return QString();
    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_DevNode_PropertyW(devInst, &key, &propType,
                                  reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS || propType != DEVPROP_TYPE_STRING || bufferSize == 0)
        return QString();
    return QString::fromWCharArray(reinterpret_cast<LPCWSTR>(buffer.constData())).trimmed();
}

int readDevNodeBattery(DEVINST devInst)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    CONFIGRET cr = CM_Get_DevNode_PropertyW(devInst, &kPkeyBluetoothBattery,
                                            &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return -1;
    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_DevNode_PropertyW(devInst, &kPkeyBluetoothBattery, &propType,
                                  reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS || bufferSize == 0)
        return -1;
    if (propType == DEVPROP_TYPE_BYTE) {
        const int value = static_cast<quint8>(buffer.at(0));
        if (value >= 0 && value <= 100)
            return value;
    }
    return -1;
}

bool readDevNodeConnected(DEVINST devInst)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    CONFIGRET cr = CM_Get_DevNode_PropertyW(devInst, &kPkeyBluetoothConnected,
                                            &propType, nullptr, &size, 0);
    if (cr != CR_BUFFER_SMALL || size == 0)
        return false;
    QByteArray buffer(static_cast<int>(size), 0);
    ULONG bufferSize = size;
    cr = CM_Get_DevNode_PropertyW(devInst, &kPkeyBluetoothConnected, &propType,
                                  reinterpret_cast<PBYTE>(buffer.data()), &bufferSize, 0);
    if (cr != CR_SUCCESS || bufferSize == 0)
        return false;
    if (propType == DEVPROP_TYPE_BOOLEAN || propType == DEVPROP_TYPE_BYTE)
        return buffer.at(0) != 0;
    return false;
}

bool readDevNodeConnectedKnown(DEVINST devInst)
{
    DEVPROPTYPE propType = 0;
    ULONG size = 0;
    CONFIGRET cr = CM_Get_DevNode_PropertyW(devInst, &kPkeyBluetoothConnected,
                                            &propType, nullptr, &size, 0);
    return cr == CR_BUFFER_SMALL && size > 0;
}

// 枚举当前蓝牙设备根节点：MAC -> 名称 + Windows 蓝牙电量属性
QHash<QString, BluetoothDeviceInfo> scanBluetoothDevices()
{
    QHash<QString, BluetoothDeviceInfo> result;
    const ULONG flags = 0x00000100; // CM_GETIDLIST_FILTER_PRESENT
    ULONG length = 0;
    if (CM_Get_Device_ID_List_SizeW(&length, nullptr, flags) != CR_SUCCESS || length == 0)
        return result;
    QVector<wchar_t> ids(static_cast<int>(length), 0);
    if (CM_Get_Device_ID_ListW(nullptr, ids.data(), length, flags) != CR_SUCCESS)
        return result;

    for (const wchar_t *ptr = ids.constData(); *ptr != L'\0'; ptr += wcslen(ptr) + 1) {
        const QString instance = QString::fromWCharArray(ptr);
        const QString upper = instance.toUpper();
        if (!upper.startsWith(QStringLiteral("BTHLE\\"))
                && !upper.startsWith(QStringLiteral("BTHENUM\\")))
            continue;
        int macStart = -1;
        bool isRoot = false;
        if (upper.startsWith(QStringLiteral("BTHLE\\DEV_"))) {
            macStart = 10;
            isRoot = true;
        } else if (upper.startsWith(QStringLiteral("BTHENUM\\DEV_"))) {
            macStart = 12;
            isRoot = true;
        } else {
            // 服务节点等无 \DEV_ 的蓝牙节点：取实例 ID 中最后一个独立 12 位十六进制 MAC
            int found = -1;
            for (int i = 0; i + 12 <= upper.size(); ++i) {
                const bool beforeOk = i == 0 || !isAsciiHex(upper.at(i - 1));
                const bool afterOk = i + 12 >= upper.size() || !isAsciiHex(upper.at(i + 12));
                if (!beforeOk || !afterOk)
                    continue;
                bool ok = true;
                for (int j = i; j < i + 12; ++j) {
                    if (!isAsciiHex(upper.at(j))) {
                        ok = false;
                        break;
                    }
                }
                if (ok)
                    found = i;
            }
            if (found >= 0)
                macStart = found;
        }
        if (macStart < 0 || macStart + 12 > upper.size())
            continue;
        const QString mac = upper.mid(macStart, 12);
        bool hex = true;
        for (QChar ch : mac) {
            if (!isAsciiHex(ch)) {
                hex = false;
                break;
            }
        }
        if (!hex)
            continue;
        if (mac == QLatin1String("000000000000") || mac == QLatin1String("FFFFFFFFFFFF")
                || mac == QLatin1String("00805F9B34FB"))
            continue;
        if (isRoot && macStart + 12 < upper.size()
                && upper.at(macStart + 12) != QLatin1Char('\\'))
            continue;

        DEVINST devInst = 0;
        if (CM_Locate_DevNodeW(&devInst, const_cast<LPWSTR>(ptr), CM_LOCATE_DEVNODE_NORMAL)
                != CR_SUCCESS)
            continue;
        BluetoothDeviceInfo &info = result[mac];
        if (isRoot || info.name.isEmpty()) {
            const QString name = readDevNodeString(devInst, kPkeyDeviceFriendlyName);
            if (!name.isEmpty() && (isRoot || info.name.isEmpty()))
                info.name = name;
        }
        if (info.battery < 0)
            info.battery = readDevNodeBattery(devInst);
        if (readDevNodeConnectedKnown(devInst)) {
            info.connectedKnown = true;
            if (readDevNodeConnected(devInst))
                info.connected = true;
        }
        if (info.kind.isEmpty())
            info.kind = bluetoothKindFromName(info.name);
    }
    return result;
}

// 解析接口路径中的接口号（&mi_XX），无该段时视为 0
int interfaceNumber(const QString &path)
{
    const int index = path.indexOf(QStringLiteral("&mi_"), 0, Qt::CaseInsensitive);
    if (index < 0)
        return 0;
    bool ok = false;
    const int number = path.mid(index + 4, 2).toInt(&ok, 16);
    return ok ? number : 0;
}

// 解析接口路径中的集合号（&colXX），无该段时返回 -1
int collectionNumber(const QString &path)
{
    const int index = path.indexOf(QStringLiteral("&col"), 0, Qt::CaseInsensitive);
    if (index < 0)
        return -1;
    bool ok = false;
    const int number = path.mid(index + 4, 2).toInt(&ok, 16);
    return ok ? number : -1;
}

// 主接口优先级：标准鼠标/键盘/手柄 > 多媒体/电话 > 厂商自定义 > 其他
int usagePriority(quint16 page, quint16 usage)
{
    if (page == 0x01 && (usage == 0x01 || usage == 0x02 || usage == 0x04
                         || usage == 0x05 || usage == 0x06 || usage == 0x07 || usage == 0x08))
        return 3;
    if (page == 0x0C || page == 0x0B)
        return 2;
    if (page >= 0xFF00)
        return 1;
    return 0;
}

// 读取报表时按需打开接口句柄：键盘/鼠标集合常拒绝读写访问，退化为零访问仍可收发 Feature 报告
struct Candidate {
    QString vidpid;
    QString serial;
    QString path;
    QStringList productNames;
    QStringList friendlyNames;
    QSet<QString> connections;
    int battery = -1;
    bool flagMouse = false;
    bool flagKeyboard = false;
    bool flagGamepad = false;
    bool flagConsumer = false;
    bool flagTelephony = false;
    bool flagDigitizer = false;
    int primaryInterface = -1;
    int primaryPriority = -1;
    quint16 primaryUsagePage = 0;
    quint16 primaryUsage = 0;
    bool isBluetooth = false;
    QString bluetoothMac;
    QString diagnosticPath;
    QString protocolTypeHint;
    QString protocolNameHint;
    QString protocolConnectionHint;
    bool protocolMatched = false;
    bool protocolOffline = false;
    bool protocolOnlineKnown = false;
    bool protocolOnline = false;
};

QString detectType(const Candidate &c)
{
    const QString nameSource = c.productNames.isEmpty()
            ? c.friendlyNames.join(QLatin1Char(' '))
            : c.productNames.join(QLatin1Char(' '));
    const QString lower = nameSource.toLower();

    // 灯控/灯带设备常命名为 "xxx LED Controller"，不能按 gamepad 的 controller 关键词识别
    const bool lightingDevice = lower.contains(QStringLiteral("led controller"))
            || lower.contains(QStringLiteral("aura led"))
            || lower.contains(QStringLiteral("rgb controller"))
            || lower.contains(QStringLiteral("lighting controller"))
            || lower.contains(QStringLiteral("fan controller"));
    if (containsAny(lower, headsetKeywords()))
        return QStringLiteral("headset");
    if (!lightingDevice && containsAny(lower, gamepadKeywords()))
        return QStringLiteral("gamepad");
    if (containsAny(lower, mouseKeywords()))
        return QStringLiteral("mouse");
    if (containsAny(lower, keyboardKeywords()))
        return QStringLiteral("keyboard");

    // 已知蓝牙型号固定类型，避免复合 HID 集合/枚举顺序影响主集合判断
    if (c.vidpid == QLatin1String("1532:0095"))
        return QStringLiteral("mouse");
    if (c.vidpid == QLatin1String("3554:FA07"))
        return QStringLiteral("keyboard");

    // 以最小接口号的主集合识别类型：键盘/鼠标常附带厂商或多媒体子集合
    if (c.primaryInterface >= 0) {
        if (c.primaryUsagePage == 0x01) {
            switch (c.primaryUsage) {
            case 0x01: // Pointer
            case 0x02: // Mouse
                return QStringLiteral("mouse");
            case 0x04: // Joystick
            case 0x05: // Game Pad
            case 0x08: // Multi-axis Controller
                return QStringLiteral("gamepad");
            case 0x06: // Keyboard
            case 0x07: // Keypad
                return QStringLiteral("keyboard");
            default:
                break;
            }
        } else if (c.primaryUsagePage == 0x0C || c.primaryUsagePage == 0x0B) {
            return QStringLiteral("headset");
        }
    }

    // 协议适配层声明的设备类型（部分第三方协议族可提供精确型号类型）
    if (!c.protocolTypeHint.isEmpty())
        return c.protocolTypeHint;

    // 汇总集合兜底
    if (c.flagKeyboard)
        return QStringLiteral("keyboard");
    if (c.flagMouse)
        return QStringLiteral("mouse");
    if (c.flagGamepad)
        return QStringLiteral("gamepad");
    if (c.flagConsumer || c.flagTelephony)
        return QStringLiteral("headset");
    return QStringLiteral("other");
}

QString chooseName(const Candidate &c, const QString &type, const QString &vidpid)
{
    auto matchesType = [&type](const QString &name) {
        const QString lower = name.toLower();
        if (type == QLatin1String("headset"))
            return containsAny(lower, headsetKeywords());
        if (type == QLatin1String("gamepad"))
            return containsAny(lower, gamepadKeywords());
        if (type == QLatin1String("mouse"))
            return containsAny(lower, mouseKeywords());
        if (type == QLatin1String("keyboard"))
            return containsAny(lower, keyboardKeywords());
        return false;
    };

    for (const QString &name : c.productNames) {
        if (matchesType(name))
            return name;
    }
    for (const QString &name : c.productNames) {
        if (!isGenericName(name))
            return name;
    }
    for (const QString &name : c.friendlyNames) {
        if (!isGenericName(name))
            return name;
    }
    if (!c.productNames.isEmpty())
        return c.productNames.first();
    if (!c.friendlyNames.isEmpty())
        return c.friendlyNames.first();
    return QStringLiteral("HID 设备 (%1)").arg(vidpid);
}

QString chooseConnection(const QSet<QString> &connections)
{
    if (connections.contains(QStringLiteral("蓝牙")))
        return QStringLiteral("蓝牙");
    if (connections.contains(QStringLiteral("2.4G")))
        return QStringLiteral("2.4G");
    return QStringLiteral("有线");
}

QVariantList scanHidDevices()
{
    QVariantList result;

    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devInfoSet = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr,
                                               DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfoSet == INVALID_HANDLE_VALUE)
        return result;

    QMap<QString, Candidate> groups;
    const QHash<QString, BluetoothDeviceInfo> bluetoothDevices = scanBluetoothDevices();
    if (gDiag && gDiag->active) {
        for (auto btIt = bluetoothDevices.constBegin(); btIt != bluetoothDevices.constEnd(); ++btIt) {
            QVariantMap bt;
            bt.insert(QStringLiteral("mac"), maskMacAddress(btIt.key()));
            bt.insert(QStringLiteral("name"), btIt.value().name);
            bt.insert(QStringLiteral("battery"), btIt.value().battery);
            bt.insert(QStringLiteral("connected"), btIt.value().connected);
            bt.insert(QStringLiteral("connectedKnown"), btIt.value().connectedKnown);
            bt.insert(QStringLiteral("kind"), btIt.value().kind);
            gDiag->bluetoothDevices.append(bt);
        }
    }

    for (DWORD index = 0; ; ++index) {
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

        const QString devicePath = QString::fromWCharArray(detail->DevicePath);
        if (devicePath.isEmpty())
            continue;

        const bool bluetoothPath = isBluetoothHidPath(devicePath);
        const QString bluetoothMac = bluetoothPath ? bluetoothMacFromHidPath(devicePath)
                                                   : QString();

        // 枚举阶段零访问打开：不占用系统键盘/鼠标集合
        HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(devicePath.utf16()),
                               0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            continue;

        HIDD_ATTRIBUTES attrs;
        ZeroMemory(&attrs, sizeof(attrs));
        attrs.Size = sizeof(attrs);
        if (!HidD_GetAttributes(h, &attrs)) {
            CloseHandle(h);
            continue;
        }
        const QString vidpid = QStringLiteral("%1:%2")
                .arg(attrs.VendorID, 4, 16, QLatin1Char('0'))
                .arg(attrs.ProductID, 4, 16, QLatin1Char('0'))
                .toUpper();

        const QString product = hidString(h, false);
        const QString serial = hidString(h, true);
        QString friendly;
        queryInterfaceString(devicePath, kPkeyDeviceInterfaceFriendlyName, friendly);

        bool flagMouse = false;
        bool flagKeyboard = false;
        bool flagGamepad = false;
        bool flagConsumer = false;
        bool flagTelephony = false;
        bool flagDigitizer = false;
        bool hasCaps = false;
        quint16 capsUsagePage = 0;
        quint16 capsUsage = 0;
        int featureReportLength = 0;
        int inputReportLength = 0;
        int outputReportLength = 0;
        int battery = -1;
        QString interfaceTypeHint;
        QString interfaceNameHint;
        QString interfaceConnectionHint;
        bool interfaceProtocolMatched = false;
        bool interfaceOffline = false;
        bool interfaceOnlineKnown = false;
        bool interfaceOnline = false;

        if (gDiag && gDiag->active) {
            gDiag->currentVidpid = vidpid;
            gDiag->currentPath = sanitizeDevicePath(devicePath, serial, bluetoothMac);
        }

        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps;
            ZeroMemory(&caps, sizeof(caps));
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS) {
                hasCaps = true;
                capsUsagePage = caps.UsagePage;
                capsUsage = caps.Usage;
                featureReportLength = caps.FeatureReportByteLength;
                inputReportLength = caps.InputReportByteLength;
                outputReportLength = caps.OutputReportByteLength;

                if (caps.UsagePage == 0x01) {
                    switch (caps.Usage) {
                    case 0x01: // Pointer
                    case 0x02: // Mouse
                        flagMouse = true;
                        break;
                    case 0x04: // Joystick
                    case 0x05: // Game Pad
                    case 0x08: // Multi-axis Controller
                        flagGamepad = true;
                        break;
                    case 0x06: // Keyboard
                    case 0x07: // Keypad
                        flagKeyboard = true;
                        break;
                    default:
                        break;
                    }
                } else if (caps.UsagePage == 0x0C) {
                    flagConsumer = true;
                } else if (caps.UsagePage == 0x0B) {
                    flagTelephony = true;
                } else if (caps.UsagePage == 0x0D) {
                    flagDigitizer = true;
                }

                if (!bluetoothPath) {
                    BatteryProtocols::Context context;
                    context.path = devicePath;
                    context.vendorId = attrs.VendorID;
                    context.productId = attrs.ProductID;
                    context.productName = product;
                    context.friendlyName = friendly;
                    context.usagePage = capsUsagePage;
                    context.usage = capsUsage;
                    context.interfaceNumber = interfaceNumber(devicePath);
                    context.inputReportLength = inputReportLength;
                    context.outputReportLength = outputReportLength;
                    context.featureReportLength = featureReportLength;
                    context.isBluetooth = bluetoothPath;

                    const BatteryProtocols::Result protocolResult =
                            BatteryProtocols::BatteryProtocolRegistry::instance().read(context);
                    if (protocolResult.battery >= 0)
                        battery = protocolResult.battery;
                    if (!protocolResult.protocol.isEmpty())
                        interfaceProtocolMatched = true;
                    if (protocolResult.offline)
                        interfaceOffline = true;
                    if (protocolResult.onlineKnown) {
                        interfaceOnlineKnown = true;
                        interfaceOnline = protocolResult.online;
                    }
                    if (!protocolResult.suggestedType.isEmpty())
                        interfaceTypeHint = protocolResult.suggestedType;
                    if (!protocolResult.suggestedName.isEmpty())
                        interfaceNameHint = protocolResult.suggestedName;
                    if (!protocolResult.suggestedConnection.isEmpty())
                        interfaceConnectionHint = protocolResult.suggestedConnection;
                }
            }
            HidD_FreePreparsedData(pp);
        }
        if (attrs.VendorID == 0x3554 && attrs.ProductID == 0xFA09)
            flagKeyboard = true;
        CloseHandle(h);

        const QString containerId = queryContainerId(devicePath);

        // 同一物理设备的多个 HID 接口合并为一个设备；蓝牙 HID 按设备 MAC 合并
        QString groupKey;
        if (bluetoothPath && !bluetoothMac.isEmpty())
            groupKey = QStringLiteral("bt:") + bluetoothMac;
        else
            groupKey = !containerId.isEmpty()
                    ? QStringLiteral("c:") + containerId
                    : vidpid + QLatin1Char('|') + serial;
        Candidate &candidate = groups[groupKey];
        if (candidate.vidpid.isEmpty())
            candidate.vidpid = vidpid;
        candidate.isBluetooth = candidate.isBluetooth || bluetoothPath;
        if (candidate.bluetoothMac.isEmpty() && !bluetoothMac.isEmpty())
            candidate.bluetoothMac = bluetoothMac;
        if (candidate.path.isEmpty())
            candidate.path = devicePath;
        if (candidate.diagnosticPath.isEmpty() && gDiag && gDiag->active)
            candidate.diagnosticPath = gDiag->currentPath;
        if (candidate.serial.isEmpty() && !serial.isEmpty())
            candidate.serial = serial;
        if (!product.isEmpty() && !candidate.productNames.contains(product))
            candidate.productNames.append(product);
        if (!friendly.isEmpty() && !candidate.friendlyNames.contains(friendly))
            candidate.friendlyNames.append(friendly);

        QString connection = connectionFromPath(devicePath,
                                                product.isEmpty() ? friendly : product);
        if (!bluetoothPath) {
            const QString knownHint = knownConnectionHint(attrs.VendorID, attrs.ProductID);
            if (!knownHint.isEmpty())
                connection = knownHint;
        }
        if (!bluetoothPath && connection != QStringLiteral("蓝牙")
                && attrs.VendorID == 0x1532
                && BatteryProtocols::razerTransactionId(attrs.ProductID,
                                      product.isEmpty() ? friendly : product) >= 0) {
            connection = QStringLiteral("2.4G");
        }
        if (!interfaceConnectionHint.isEmpty())
            connection = interfaceConnectionHint;
        candidate.connections.insert(connection);

        candidate.flagMouse = candidate.flagMouse || flagMouse;
        candidate.flagKeyboard = candidate.flagKeyboard || flagKeyboard;
        candidate.flagGamepad = candidate.flagGamepad || flagGamepad;
        candidate.flagConsumer = candidate.flagConsumer || flagConsumer;
        candidate.flagTelephony = candidate.flagTelephony || flagTelephony;
        candidate.flagDigitizer = candidate.flagDigitizer || flagDigitizer;
        candidate.protocolMatched = candidate.protocolMatched || interfaceProtocolMatched;
        if (battery >= 0)
            candidate.protocolOffline = false;
        else if (interfaceOffline)
            candidate.protocolOffline = true;
        if (interfaceOnlineKnown) {
            candidate.protocolOnlineKnown = true;
            candidate.protocolOnline = interfaceOnline;
        }
        if (candidate.protocolTypeHint.isEmpty() && !interfaceTypeHint.isEmpty())
            candidate.protocolTypeHint = interfaceTypeHint;
        if (candidate.protocolNameHint.isEmpty() && !interfaceNameHint.isEmpty())
            candidate.protocolNameHint = interfaceNameHint;
        if (candidate.protocolConnectionHint.isEmpty() && !interfaceConnectionHint.isEmpty())
            candidate.protocolConnectionHint = interfaceConnectionHint;
        if (battery >= 0 && (candidate.battery < 0 || battery > candidate.battery))
            candidate.battery = battery;

        if (hasCaps) {
            const int mi = interfaceNumber(devicePath);
            const int priority = usagePriority(capsUsagePage, capsUsage);
            if (candidate.primaryInterface < 0 || mi < candidate.primaryInterface
                    || (mi == candidate.primaryInterface && priority > candidate.primaryPriority)) {
                candidate.primaryInterface = mi;
                candidate.primaryPriority = priority;
                candidate.primaryUsagePage = capsUsagePage;
                candidate.primaryUsage = capsUsage;
            }
        }

        if (gDiag && gDiag->active) {
            QVariantMap iface;
            iface.insert(QStringLiteral("vidpid"), vidpid);
            iface.insert(QStringLiteral("product"), product);
            iface.insert(QStringLiteral("friendlyName"), friendly);
            iface.insert(QStringLiteral("serialHash"), sha1Short(serial));
            iface.insert(QStringLiteral("path"), gDiag->currentPath);
            iface.insert(QStringLiteral("interfaceNumber"), interfaceNumber(devicePath));
            iface.insert(QStringLiteral("hasCaps"), hasCaps);
            iface.insert(QStringLiteral("usagePage"), hex16(capsUsagePage));
            iface.insert(QStringLiteral("usage"), hex16(capsUsage));
            iface.insert(QStringLiteral("featureReportLength"), featureReportLength);
            iface.insert(QStringLiteral("inputReportLength"), inputReportLength);
            iface.insert(QStringLiteral("outputReportLength"), outputReportLength);
            iface.insert(QStringLiteral("isBluetoothPath"), bluetoothPath);
            iface.insert(QStringLiteral("bluetoothMac"), maskMacAddress(bluetoothMac));
            iface.insert(QStringLiteral("containerId"), containerId.isEmpty()
                         ? QString() : sha1Short(containerId));
            iface.insert(QStringLiteral("connection"), connection);
            iface.insert(QStringLiteral("battery"), battery);
            QVariantMap flags;
            flags.insert(QStringLiteral("mouse"), flagMouse);
            flags.insert(QStringLiteral("keyboard"), flagKeyboard);
            flags.insert(QStringLiteral("gamepad"), flagGamepad);
            flags.insert(QStringLiteral("consumer"), flagConsumer);
            flags.insert(QStringLiteral("telephony"), flagTelephony);
            flags.insert(QStringLiteral("digitizer"), flagDigitizer);
            iface.insert(QStringLiteral("flags"), flags);
            iface.insert(QStringLiteral("protocolMatched"), interfaceProtocolMatched);
            iface.insert(QStringLiteral("protocolOffline"), interfaceOffline);
            gDiag->interfaces.append(iface);
        }
    }

    SetupDiDestroyDeviceInfoList(devInfoSet);

    struct OutputEntry {
        QString id;
        QString name;
        QString type;
        QString connection;
        QString vidpid;
        QString path;
        QString diagnosticPath;
        int battery = -1;
        bool isBluetooth = false;
        bool wiredFallback = false;
        bool online = true;
        bool unadapted = false;
    };
    QVector<OutputEntry> entries;

    auto normalizedModelName = [](QString value) {
        value = value.toLower();
        value.remove(QStringLiteral("razer"));
        value.remove(QLatin1Char(' '));
        return value;
    };

    for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
        const Candidate &candidate = it.value();

        const BluetoothDeviceInfo *bluetoothInfo = nullptr;
        if (candidate.isBluetooth && !candidate.bluetoothMac.isEmpty()) {
            const auto btIt = bluetoothDevices.constFind(candidate.bluetoothMac);
            if (btIt != bluetoothDevices.constEnd())
                bluetoothInfo = &btIt.value();
        }

        QString type = detectType(candidate);
        // 蓝牙 HID 候选集合可能没有产品串（如 BLE HOGP）；优先采用 Windows 蓝牙节点识别出的类型
        if (candidate.isBluetooth && bluetoothInfo && !bluetoothInfo->kind.isEmpty())
            type = bluetoothInfo->kind;
        QString name = chooseName(candidate, type, candidate.vidpid);
        if (bluetoothInfo && !bluetoothInfo->name.isEmpty())
            name = bluetoothInfo->name;
        if (!candidate.protocolNameHint.isEmpty())
            name = candidate.protocolNameHint;

        const bool goodName = !isGenericName(name)
                && !name.startsWith(QStringLiteral("HID 设备 ("));
        const bool knownType = type != QLatin1String("other");

        int battery = candidate.battery;
        if (bluetoothInfo && bluetoothInfo->battery >= 0)
            battery = bluetoothInfo->battery;

        const QString connection = chooseConnection(candidate.connections);

        QString rawKey = candidate.vidpid + QLatin1Char('|');
        if (!candidate.serial.isEmpty())
            rawKey += candidate.serial;
        else
            rawKey += name;
        if (!it.key().startsWith(QStringLiteral("c:")))
            rawKey = it.key();
        const QString id = QString::fromLatin1(
                    QCryptographicHash::hash(rawKey.toUtf8(), QCryptographicHash::Sha1)
                    .toHex().left(16));

        if (gDiag && gDiag->active) {
            QVariantMap cm;
            cm.insert(QStringLiteral("deviceId"), id);
            cm.insert(QStringLiteral("groupKey"), sanitizeGroupKey(it.key()));
            cm.insert(QStringLiteral("vidpid"), candidate.vidpid);
            cm.insert(QStringLiteral("productNames"), stringListToVariant(candidate.productNames));
            cm.insert(QStringLiteral("friendlyNames"), stringListToVariant(candidate.friendlyNames));
            cm.insert(QStringLiteral("serialHash"), sha1Short(candidate.serial));
            cm.insert(QStringLiteral("path"), candidate.diagnosticPath);
            QStringList connectionList;
            for (const QString &value : candidate.connections)
                connectionList.append(value);
            connectionList.sort();
            cm.insert(QStringLiteral("connections"), stringListToVariant(connectionList));
            cm.insert(QStringLiteral("batteryFromInterfaces"), candidate.battery);
            cm.insert(QStringLiteral("isBluetooth"), candidate.isBluetooth);
            cm.insert(QStringLiteral("bluetoothMac"), maskMacAddress(candidate.bluetoothMac));
            QVariantMap flags;
            flags.insert(QStringLiteral("mouse"), candidate.flagMouse);
            flags.insert(QStringLiteral("keyboard"), candidate.flagKeyboard);
            flags.insert(QStringLiteral("gamepad"), candidate.flagGamepad);
            flags.insert(QStringLiteral("consumer"), candidate.flagConsumer);
            flags.insert(QStringLiteral("telephony"), candidate.flagTelephony);
            flags.insert(QStringLiteral("digitizer"), candidate.flagDigitizer);
            cm.insert(QStringLiteral("flags"), flags);
            cm.insert(QStringLiteral("primaryInterface"), candidate.primaryInterface);
            cm.insert(QStringLiteral("primaryPriority"), candidate.primaryPriority);
            cm.insert(QStringLiteral("primaryUsagePage"), hex16(candidate.primaryUsagePage));
            cm.insert(QStringLiteral("primaryUsage"), hex16(candidate.primaryUsage));
            cm.insert(QStringLiteral("detectedType"), type);
            cm.insert(QStringLiteral("detectedName"), name);
            cm.insert(QStringLiteral("typeIsKnown"), knownType);
            cm.insert(QStringLiteral("nameIsGood"), goodName);
            cm.insert(QStringLiteral("protocolTypeHint"), candidate.protocolTypeHint);
            cm.insert(QStringLiteral("protocolNameHint"), candidate.protocolNameHint);
            cm.insert(QStringLiteral("protocolConnectionHint"), candidate.protocolConnectionHint);
            cm.insert(QStringLiteral("protocolMatched"), candidate.protocolMatched);
            cm.insert(QStringLiteral("protocolOffline"), candidate.protocolOffline);
            cm.insert(QStringLiteral("bluetoothInfoMatched"), bluetoothInfo != nullptr);
            if (bluetoothInfo) {
                cm.insert(QStringLiteral("bluetoothName"), bluetoothInfo->name);
                cm.insert(QStringLiteral("bluetoothBattery"), bluetoothInfo->battery);
                cm.insert(QStringLiteral("bluetoothConnected"), bluetoothInfo->connected);
                cm.insert(QStringLiteral("bluetoothConnectedKnown"), bluetoothInfo->connectedKnown);
            }
            gDiag->candidates.append(cm);
        }

        // 协议明确报告当前设备/接收器离线、休眠或关机时不生成条目
        if (battery < 0 && candidate.protocolOffline) {
            if (gDiag && gDiag->active) {
                QVariantMap out;
                out.insert(QStringLiteral("deviceId"), id);
                out.insert(QStringLiteral("name"), name);
                out.insert(QStringLiteral("type"), type);
                out.insert(QStringLiteral("connection"), connection);
                out.insert(QStringLiteral("vidpid"), candidate.vidpid);
                out.insert(QStringLiteral("battery"), battery);
                out.insert(QStringLiteral("isBluetooth"), candidate.isBluetooth);
                out.insert(QStringLiteral("included"), false);
                out.insert(QStringLiteral("note"),
                           QStringLiteral("skipped: protocol reports device/receiver offline or asleep"));
                gDiag->devices.append(out);
            }
            continue;
        }

        // 跳过没有真实名称且读不到电量的系统通用 HID 集合
        if (battery < 0 && (!goodName || !knownType)) {
            if (gDiag && gDiag->active) {
                QVariantMap out;
                out.insert(QStringLiteral("deviceId"), id);
                out.insert(QStringLiteral("name"), name);
                out.insert(QStringLiteral("type"), type);
                out.insert(QStringLiteral("connection"), connection);
                out.insert(QStringLiteral("vidpid"), candidate.vidpid);
                out.insert(QStringLiteral("battery"), battery);
                out.insert(QStringLiteral("isBluetooth"), candidate.isBluetooth);
                out.insert(QStringLiteral("included"), false);
                out.insert(QStringLiteral("note"),
                           QStringLiteral("skipped: generic/unreadable HID collection"));
                gDiag->devices.append(out);
            }
            continue;
        }

        bool wiredFallback = false;
        if (battery < 0 && connection == QStringLiteral("有线")) {
            battery = 100;
            wiredFallback = true;
        }

        OutputEntry entry;
        entry.id = id;
        entry.name = name;
        entry.type = type;
        entry.connection = connection;
        entry.vidpid = candidate.vidpid;
        entry.path = candidate.path;
        entry.diagnosticPath = candidate.diagnosticPath;
        entry.battery = battery;
        entry.isBluetooth = candidate.isBluetooth;
        entry.wiredFallback = wiredFallback;
        // 2.4G 接收器常驻 USB 枚举且协议未适配时，无法判断设备在线状态，统一显示“未适配”
        bool online = candidate.isBluetooth || connection != QStringLiteral("2.4G")
                || battery >= 0;
        if (candidate.protocolOnlineKnown && connection == QStringLiteral("2.4G"))
            online = candidate.protocolOnline;
        entry.online = online;
        entry.unadapted = !candidate.isBluetooth && connection == QStringLiteral("2.4G")
                && battery < 0 && !candidate.protocolMatched;
        if (entry.unadapted)
            entry.online = false;
        entries.append(entry);
    }

    // 设备改走蓝牙后 USB 2.4G 接收器仍会被枚举：
    // 接收器未读到电量且存在同名或同厂商同类型的蓝牙设备时隐藏该 2.4G 条目
    auto looksLikeReceiver = [](const QString &value) {
        const QString lower = value.toLower();
        return lower.contains(QStringLiteral("receiver"))
                || lower.contains(QStringLiteral("dongle"))
                || lower.contains(QStringLiteral("2.4g"))
                || value.contains(QStringLiteral("接收器"));
    };

    for (int i = 0; i < entries.size(); ++i) {
        const OutputEntry &entry = entries.at(i);
        if (!entry.isBluetooth && !entry.unadapted && entry.connection == QStringLiteral("2.4G")
                && entry.battery < 0) {
            bool hidden = false;
            for (int j = 0; j < entries.size() && !hidden; ++j) {
                if (i == j)
                    continue;
                const OutputEntry &bluetoothEntry = entries.at(j);
                if (!bluetoothEntry.isBluetooth || bluetoothEntry.type != entry.type)
                    continue;
                const bool sameModel = !entry.name.isEmpty()
                        && normalizedModelName(entry.name)
                        == normalizedModelName(bluetoothEntry.name);
                const bool sameVendor = entry.vidpid.size() >= 4
                        && bluetoothEntry.vidpid.size() >= 4
                        && entry.vidpid.left(4) == bluetoothEntry.vidpid.left(4);
                if (sameModel || (sameVendor && looksLikeReceiver(entry.name)))
                    hidden = true;
            }
            if (hidden) {
                if (gDiag && gDiag->active) {
                    QVariantMap out;
                    out.insert(QStringLiteral("deviceId"), entry.id);
                    out.insert(QStringLiteral("name"), entry.name);
                    out.insert(QStringLiteral("type"), entry.type);
                    out.insert(QStringLiteral("connection"), entry.connection);
                    out.insert(QStringLiteral("vidpid"), entry.vidpid);
                    out.insert(QStringLiteral("battery"), entry.battery);
                    out.insert(QStringLiteral("isBluetooth"), entry.isBluetooth);
                    out.insert(QStringLiteral("included"), false);
                    out.insert(QStringLiteral("note"),
                               QStringLiteral("hidden: 2.4G receiver covered by a bluetooth device"));
                    gDiag->devices.append(out);
                }
                continue;
            }
        }

        if (gDiag && gDiag->active) {
            QVariantMap out;
            out.insert(QStringLiteral("deviceId"), entry.id);
            out.insert(QStringLiteral("name"), entry.name);
            out.insert(QStringLiteral("type"), entry.type);
            out.insert(QStringLiteral("connection"), entry.connection);
            out.insert(QStringLiteral("vidpid"), entry.vidpid);
            out.insert(QStringLiteral("battery"), entry.battery);
            out.insert(QStringLiteral("isBluetooth"), entry.isBluetooth);
            out.insert(QStringLiteral("wiredFallback100"), entry.wiredFallback);
            out.insert(QStringLiteral("online"), entry.online);
            out.insert(QStringLiteral("unadapted"), entry.unadapted);
            out.insert(QStringLiteral("state"), entry.unadapted
                       ? QStringLiteral("unadapted")
                       : entry.online ? QStringLiteral("online") : QStringLiteral("offline"));
            out.insert(QStringLiteral("path"), entry.diagnosticPath);
            out.insert(QStringLiteral("included"), true);
            gDiag->devices.append(out);
        }

        QVariantMap map;
        map.insert(QStringLiteral("id"), entry.id);
        map.insert(QStringLiteral("name"), entry.name);
        map.insert(QStringLiteral("type"), entry.type);
        map.insert(QStringLiteral("connection"), entry.connection);
        map.insert(QStringLiteral("battery"), entry.battery);
        map.insert(QStringLiteral("vidpid"), entry.vidpid);
        map.insert(QStringLiteral("path"), entry.path);
        map.insert(QStringLiteral("online"), entry.online);
        map.insert(QStringLiteral("unadapted"), entry.unadapted);
        map.insert(QStringLiteral("state"), entry.unadapted
                   ? QStringLiteral("unadapted")
                   : entry.online ? QStringLiteral("online") : QStringLiteral("offline"));
        result.append(QVariant::fromValue(map));
    }

    // Windows 蓝牙电量兜底：有电量属性但当前没有对应 HID 接口的蓝牙外设
    // （例如仅通过 BLE GATT/系统属性暴露电量的蓝牙键盘），在设备在线且类型可判定时展示
    QSet<QString> referencedBluetoothMacs;
    for (const Candidate &candidate : groups) {
        if (!candidate.bluetoothMac.isEmpty())
            referencedBluetoothMacs.insert(candidate.bluetoothMac.toUpper());
    }
    // 已存在同名同类型的 USB 接收器条目时，不再生成蓝牙兜底卡片，避免双模设备重复展示
    QSet<QString> usbModelKeys;
    for (const OutputEntry &entry : entries) {
        if (!entry.isBluetooth && !entry.name.isEmpty())
            usbModelKeys.insert(normalizedModelName(entry.name) + QLatin1Char('|') + entry.type);
    }
    for (auto btIt = bluetoothDevices.constBegin(); btIt != bluetoothDevices.constEnd(); ++btIt) {
        const BluetoothDeviceInfo &info = btIt.value();
        if (info.battery < 0 || info.battery > 100)
            continue;
        const QString mac = btIt.key().toUpper();
        if (referencedBluetoothMacs.contains(mac))
            continue;
        if (info.connectedKnown && !info.connected)
            continue;
        const QString kind = info.kind.isEmpty() ? bluetoothKindFromName(info.name) : info.kind;
        if (kind.isEmpty() || kind == QLatin1String("other"))
            continue;
        if (!info.name.isEmpty()
                && usbModelKeys.contains(normalizedModelName(info.name) + QLatin1Char('|') + kind))
            continue;

        const QString rawKey = QStringLiteral("bt:") + mac;
        const QString id = QString::fromLatin1(
                    QCryptographicHash::hash(rawKey.toUtf8(), QCryptographicHash::Sha1)
                    .toHex().left(16));
        if (gDiag && gDiag->active) {
            QVariantMap cm;
            cm.insert(QStringLiteral("deviceId"), id);
            cm.insert(QStringLiteral("groupKey"), QStringLiteral("bt:") + maskMacAddress(mac));
            cm.insert(QStringLiteral("isBluetooth"), true);
            cm.insert(QStringLiteral("bluetoothMac"), maskMacAddress(mac));
            cm.insert(QStringLiteral("bluetoothInfoMatched"), true);
            cm.insert(QStringLiteral("bluetoothName"), info.name);
            cm.insert(QStringLiteral("bluetoothBattery"), info.battery);
            cm.insert(QStringLiteral("bluetoothConnected"), info.connected);
            cm.insert(QStringLiteral("bluetoothConnectedKnown"), info.connectedKnown);
            cm.insert(QStringLiteral("detectedType"), kind);
            cm.insert(QStringLiteral("detectedName"), info.name);
            cm.insert(QStringLiteral("source"), QStringLiteral("bluetooth-battery-only"));
            gDiag->candidates.append(cm);

            QVariantMap out;
            out.insert(QStringLiteral("deviceId"), id);
            out.insert(QStringLiteral("name"), info.name);
            out.insert(QStringLiteral("type"), kind);
            out.insert(QStringLiteral("connection"), QStringLiteral("蓝牙"));
            out.insert(QStringLiteral("vidpid"), QString());
            out.insert(QStringLiteral("battery"), info.battery);
            out.insert(QStringLiteral("isBluetooth"), true);
            out.insert(QStringLiteral("included"), true);
            out.insert(QStringLiteral("note"),
                       QStringLiteral("bluetooth-battery-only: no HID interface, Windows PnP battery"));
            gDiag->devices.append(out);
        }

        QVariantMap map;
        map.insert(QStringLiteral("id"), id);
        map.insert(QStringLiteral("name"), info.name);
        map.insert(QStringLiteral("type"), kind);
        map.insert(QStringLiteral("connection"), QStringLiteral("蓝牙"));
        map.insert(QStringLiteral("battery"), info.battery);
        map.insert(QStringLiteral("vidpid"), QString());
        map.insert(QStringLiteral("path"), QString());
        result.append(QVariant::fromValue(map));
    }

    return result;
}

} // namespace

void batteryDiagEvent(const QString &protocol, const QString &stage, bool ok, int result,
                      const QString &detail, const QByteArray &request,
                      const QByteArray &response)
{
    diagEvent(protocol, stage, ok, result, detail, request, response);
}

BatteryMonitor::BatteryMonitor(QObject *parent)
    : QObject(parent)
{
}

BatteryMonitor::~BatteryMonitor()
{
    if (mTimer) {
        mTimer->stop();
        delete mTimer;
        mTimer = nullptr;
    }
}

void BatteryMonitor::start()
{
    if (!mTimer) {
        mTimer = new QTimer(this);
        connect(mTimer, &QTimer::timeout, this, &BatteryMonitor::poll);
        mTimer->setInterval(30000);
    }
    mState = true;
    mTimer->start();
    poll();
}

void BatteryMonitor::stop()
{
    mState = false;
    if (mTimer)
        mTimer->stop();
}

void BatteryMonitor::poll()
{
    if (!mState)
        return;
    emit scanned(scanHidDevices());
}

void BatteryMonitor::diagnose(const QString &deviceId)
{
    DiagnosticRecorder recorder;
    recorder.active = true;
    recorder.startTick = GetTickCount64();

    // 复用正常扫描与协议读取流程，仅额外记录诊断事件
    gDiag = &recorder;
    scanHidDevices();
    gDiag = nullptr;
    recorder.active = false;

    const qint64 durationMs = static_cast<qint64>(GetTickCount64() - recorder.startTick);

    // 输出便于人工/工具阅读的紧凑文本（| 分隔、每行一条记录），
    // 保留协议适配所需的接口能力与事件流，去掉重复路径与冗长 JSON 结构
    auto cleanField = [](QString value) {
        value.replace(QLatin1Char('|'), QLatin1Char('/'));
        value.replace(QLatin1Char('\n'), QLatin1Char(' '));
        value.replace(QLatin1Char('\r'), QLatin1Char(' '));
        return value;
    };
    auto joinLine = [](QStringList fields) {
        while (!fields.isEmpty() && fields.last().isEmpty())
            fields.removeLast();
        return fields.join(QLatin1Char('|'));
    };
    auto flagsText = [](const QVariantMap &flags) {
        QString out;
        if (flags.value(QStringLiteral("mouse")).toBool())
            out += QLatin1Char('m');
        if (flags.value(QStringLiteral("keyboard")).toBool())
            out += QLatin1Char('k');
        if (flags.value(QStringLiteral("gamepad")).toBool())
            out += QLatin1Char('g');
        if (flags.value(QStringLiteral("consumer")).toBool())
            out += QLatin1Char('c');
        if (flags.value(QStringLiteral("telephony")).toBool())
            out += QLatin1Char('t');
        if (flags.value(QStringLiteral("digitizer")).toBool())
            out += QLatin1Char('d');
        return out.isEmpty() ? QStringLiteral("-") : out;
    };

    const bool allDevices = (deviceId == QStringLiteral("__all__"));

    QVariantMap targetCandidate;
    QVariantMap targetDevice;
    if (!allDevices) {
        for (const QVariant &value : recorder.candidates) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("deviceId")).toString() == deviceId) {
                targetCandidate = map;
                break;
            }
        }
        for (const QVariant &value : recorder.devices) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("deviceId")).toString() == deviceId) {
                targetDevice = map;
                break;
            }
        }
    }
    const QString targetVidpid = targetCandidate.value(QStringLiteral("vidpid")).toString();
    const QString targetBluetoothMac = targetCandidate.value(QStringLiteral("bluetoothMac")).toString();
    QString targetName = targetDevice.value(QStringLiteral("name")).toString();
    if (targetName.isEmpty())
        targetName = targetCandidate.value(QStringLiteral("detectedName")).toString();
    if (targetName.isEmpty())
        targetName = targetCandidate.value(QStringLiteral("bluetoothName")).toString();

    int targetInterfaces = 0;
    if (!targetVidpid.isEmpty()) {
        for (const QVariant &value : recorder.interfaces) {
            if (value.toMap().value(QStringLiteral("vidpid")).toString() == targetVidpid)
                ++targetInterfaces;
        }
    }

    QStringList lines;
    lines << QStringLiteral("v|2");
    lines << QStringLiteral("target|") + cleanField(allDevices ? QStringLiteral("all") : deviceId);
    lines << (allDevices
              ? QStringLiteral("# scope: all scanned devices including filtered; stats counts are scan-wide")
              : QStringLiteral("# scope: target device only; stats counts are scan-wide"));

    // dev: id|vidpid|name|type|conn|battery|state|pm|po|ifc|pt|pn|pc|src|note
    lines << QStringLiteral("# dev: id|vidpid|name|type|conn|battery|state|pm|po|ifc|pt|pn|pc|src|note");
    auto appendDeviceLine = [&](const QVariantMap &deviceMap, const QVariantMap &candidateMap) {
        const QString id = deviceMap.value(QStringLiteral("deviceId")).toString();
        QString state = deviceMap.value(QStringLiteral("state")).toString();
        if (state.isEmpty() && deviceMap.contains(QStringLiteral("online")))
            state = deviceMap.value(QStringLiteral("online")).toBool()
                    ? QStringLiteral("online") : QStringLiteral("offline");
        if (state.isEmpty())
            state = QStringLiteral("unlisted");
        QString connection = deviceMap.value(QStringLiteral("connection")).toString();
        if (connection.isEmpty()) {
            const QVariantList connections = candidateMap.value(QStringLiteral("connections")).toList();
            if (!connections.isEmpty())
                connection = connections.first().toString();
        }
        QString vidpid = candidateMap.value(QStringLiteral("vidpid")).toString();
        if (vidpid.isEmpty())
            vidpid = deviceMap.value(QStringLiteral("vidpid")).toString();
        QString type = deviceMap.value(QStringLiteral("type")).toString();
        if (type.isEmpty())
            type = candidateMap.value(QStringLiteral("detectedType")).toString();
        const QString battery = deviceMap.contains(QStringLiteral("battery"))
                ? QString::number(deviceMap.value(QStringLiteral("battery")).toInt())
                : QString::number(candidateMap.value(QStringLiteral("batteryFromInterfaces")).toInt());
        int ifaceCount = 0;
        if (!vidpid.isEmpty()) {
            for (const QVariant &value : recorder.interfaces) {
                if (value.toMap().value(QStringLiteral("vidpid")).toString() == vidpid)
                    ++ifaceCount;
            }
        }
        QStringList f;
        f << QStringLiteral("dev")
          << cleanField(id)
          << cleanField(vidpid)
          << cleanField(deviceMap.value(QStringLiteral("name")).toString())
          << cleanField(type)
          << cleanField(connection)
          << battery
          << state
          << (candidateMap.value(QStringLiteral("protocolMatched")).toBool()
              ? QStringLiteral("1") : QStringLiteral("0"))
          << (candidateMap.value(QStringLiteral("protocolOffline")).toBool()
              ? QStringLiteral("1") : QStringLiteral("0"))
          << (ifaceCount > 0 ? QString::number(ifaceCount) : QString())
          << cleanField(candidateMap.value(QStringLiteral("protocolTypeHint")).toString())
          << cleanField(candidateMap.value(QStringLiteral("protocolNameHint")).toString())
          << cleanField(candidateMap.value(QStringLiteral("protocolConnectionHint")).toString())
          << cleanField(candidateMap.value(QStringLiteral("source")).toString())
          << cleanField(deviceMap.value(QStringLiteral("note")).toString());
        lines << joinLine(f);
    };

    if (allDevices) {
        for (const QVariant &value : recorder.devices) {
            const QVariantMap deviceMap = value.toMap();
            QVariantMap candidateMap;
            for (const QVariant &cv : recorder.candidates) {
                const QVariantMap map = cv.toMap();
                if (map.value(QStringLiteral("deviceId")).toString()
                        == deviceMap.value(QStringLiteral("deviceId")).toString()) {
                    candidateMap = map;
                    break;
                }
            }
            appendDeviceLine(deviceMap, candidateMap);
        }
    } else if (!targetDevice.isEmpty()) {
        appendDeviceLine(targetDevice, targetCandidate);
    } else if (!targetCandidate.isEmpty()) {
        QVariantMap synthetic;
        synthetic.insert(QStringLiteral("deviceId"), deviceId);
        synthetic.insert(QStringLiteral("vidpid"), targetVidpid);
        synthetic.insert(QStringLiteral("name"), targetName);
        synthetic.insert(QStringLiteral("type"), targetCandidate.value(QStringLiteral("detectedType")));
        synthetic.insert(QStringLiteral("connection"), targetCandidate.value(QStringLiteral("connections")));
        synthetic.insert(QStringLiteral("battery"), targetCandidate.value(QStringLiteral("batteryFromInterfaces")));
        synthetic.insert(QStringLiteral("online"), false);
        appendDeviceLine(synthetic, targetCandidate);
    }

    // bt: name|battery|connected|kind
    QStringList btLines;
    const QString targetNameLower = targetName.trimmed().toLower();
    for (const QVariant &value : recorder.bluetoothDevices) {
        const QVariantMap map = value.toMap();
        const int battery = map.value(QStringLiteral("battery")).toInt();
        if (battery < 0)
            continue;
        const QString mac = map.value(QStringLiteral("mac")).toString();
        const QString name = map.value(QStringLiteral("name")).toString();
        const bool relevant = allDevices
                || (!targetBluetoothMac.isEmpty()
                    && mac.compare(targetBluetoothMac, Qt::CaseInsensitive) == 0)
                || (!targetNameLower.isEmpty()
                    && name.trimmed().toLower() == targetNameLower);
        if (!relevant)
            continue;
        QStringList f;
        f << QStringLiteral("bt")
          << cleanField(name)
          << QString::number(battery);
        if (map.value(QStringLiteral("connectedKnown")).toBool())
            f << (map.value(QStringLiteral("connected")).toBool()
                  ? QStringLiteral("1") : QStringLiteral("0"));
        else
            f << QString();
        f << cleanField(map.value(QStringLiteral("kind")).toString());
        btLines << joinLine(f);
    }
    if (!btLines.isEmpty()) {
        lines << QStringLiteral("# bt: name|battery|connected|kind");
        lines << btLines;
    }

    // cand: id|vidpid|name|type|conn|battery|flags|usage|pm|po|pt|pn|pc|btMatched|btName|btBattery|btConnected
    auto appendCandidateLine = [&](const QVariantMap &candidateMap) {
        QStringList conns;
        for (const QVariant &conn : candidateMap.value(QStringLiteral("connections")).toList())
            conns << conn.toString();
        conns.sort();
        QStringList f;
        f << QStringLiteral("cand")
          << cleanField(candidateMap.value(QStringLiteral("deviceId")).toString())
          << cleanField(candidateMap.value(QStringLiteral("vidpid")).toString())
          << cleanField(candidateMap.value(QStringLiteral("detectedName")).toString())
          << cleanField(candidateMap.value(QStringLiteral("detectedType")).toString())
          << cleanField(conns.join(QLatin1Char(',')))
          << QString::number(candidateMap.value(QStringLiteral("batteryFromInterfaces")).toInt())
          << flagsText(candidateMap.value(QStringLiteral("flags")).toMap())
          << (candidateMap.value(QStringLiteral("primaryUsagePage")).toString()
              + QLatin1Char(':') + candidateMap.value(QStringLiteral("primaryUsage")).toString())
          << (candidateMap.value(QStringLiteral("protocolMatched")).toBool()
              ? QStringLiteral("1") : QStringLiteral("0"))
          << (candidateMap.value(QStringLiteral("protocolOffline")).toBool()
              ? QStringLiteral("1") : QStringLiteral("0"))
          << cleanField(candidateMap.value(QStringLiteral("protocolTypeHint")).toString())
          << cleanField(candidateMap.value(QStringLiteral("protocolNameHint")).toString())
          << cleanField(candidateMap.value(QStringLiteral("protocolConnectionHint")).toString());
        if (candidateMap.value(QStringLiteral("bluetoothInfoMatched")).toBool()) {
            f << QStringLiteral("1")
              << cleanField(candidateMap.value(QStringLiteral("bluetoothName")).toString())
              << QString::number(candidateMap.value(QStringLiteral("bluetoothBattery")).toInt())
              << (candidateMap.value(QStringLiteral("bluetoothConnected")).toBool()
                  ? QStringLiteral("1") : QStringLiteral("0"));
        }
        lines << joinLine(f);
    };

    if (allDevices) {
        lines << QStringLiteral("# cand: id|vidpid|name|type|conn|battery|flags|usage|pm|po|pt|pn|pc|btMatched|btName|btBattery|btConnected");
        for (const QVariant &value : recorder.candidates)
            appendCandidateLine(value.toMap());
    } else if (!targetCandidate.isEmpty()) {
        lines << QStringLiteral("# cand: id|vidpid|name|type|conn|battery|flags|usage|pm|po|pt|pn|pc|btMatched|btName|btBattery|btConnected");
        appendCandidateLine(targetCandidate);
    }

    // iface: vidpid|mi|col|usagePage|usage|feat|in|out|conn|battery|flags|pm|po
    QStringList ifaceLines;
    for (const QVariant &value : recorder.interfaces) {
        const QVariantMap map = value.toMap();
        const QString vidpid = map.value(QStringLiteral("vidpid")).toString();
        const QString mac = map.value(QStringLiteral("bluetoothMac")).toString();
        const bool relevant = allDevices
                || (!targetVidpid.isEmpty() && vidpid == targetVidpid)
                || (!targetBluetoothMac.isEmpty() && mac == targetBluetoothMac);
        if (!relevant)
            continue;
        const QString path = map.value(QStringLiteral("path")).toString();
        QStringList f;
        f << QStringLiteral("iface")
          << cleanField(vidpid)
          << QString::number(map.value(QStringLiteral("interfaceNumber")).toInt())
          << QString::number(collectionNumber(path))
          << map.value(QStringLiteral("usagePage")).toString()
          << map.value(QStringLiteral("usage")).toString()
          << QString::number(map.value(QStringLiteral("featureReportLength")).toInt())
          << QString::number(map.value(QStringLiteral("inputReportLength")).toInt())
          << QString::number(map.value(QStringLiteral("outputReportLength")).toInt())
          << cleanField(map.value(QStringLiteral("connection")).toString())
          << QString::number(map.value(QStringLiteral("battery")).toInt())
          << flagsText(map.value(QStringLiteral("flags")).toMap())
          << (map.value(QStringLiteral("protocolMatched")).toBool() ? QStringLiteral("1") : QStringLiteral("0"))
          << (map.value(QStringLiteral("protocolOffline")).toBool() ? QStringLiteral("1") : QStringLiteral("0"));
        ifaceLines << joinLine(f);
    }
    if (!ifaceLines.isEmpty()) {
        lines << QStringLiteral("# iface: vidpid|mi|col|usagePage|usage|feat|in|out|conn|battery|flags|pm|po");
        lines << ifaceLines;
    }

    // evt: ms|vidpid|protocol|stage|ok|result|detail|requestHex|responseHex
    QStringList evtLines;
    for (const QVariant &value : recorder.events) {
        if (evtLines.size() >= 300)
            break;
        const QVariantMap map = value.toMap();
        const QString vidpid = map.value(QStringLiteral("vidpid")).toString();
        const QString path = map.value(QStringLiteral("path")).toString();
        const bool relevant = allDevices
                || (!targetVidpid.isEmpty() && vidpid == targetVidpid)
                || (!targetBluetoothMac.isEmpty()
                    && path.contains(targetBluetoothMac, Qt::CaseInsensitive));
        if (!relevant)
            continue;
        QStringList f;
        f << QStringLiteral("evt")
          << QString::number(map.value(QStringLiteral("tMs")).toLongLong())
          << cleanField(vidpid)
          << cleanField(map.value(QStringLiteral("protocol")).toString())
          << cleanField(map.value(QStringLiteral("stage")).toString())
          << (map.value(QStringLiteral("ok")).toBool() ? QStringLiteral("1") : QStringLiteral("0"))
          << QString::number(map.value(QStringLiteral("result")).toInt())
          << cleanField(map.value(QStringLiteral("detail")).toString())
          << map.value(QStringLiteral("requestHex")).toString()
          << map.value(QStringLiteral("responseHex")).toString();
        evtLines << joinLine(f);
    }
    if (!evtLines.isEmpty()) {
        lines << QStringLiteral("# evt: ms|vidpid|protocol|stage|ok|result|detail|requestHex|responseHex");
        lines << evtLines;
    }

    QStringList stats;
    stats << QStringLiteral("stats")
          << QString::number(durationMs)
          << QString::number(recorder.interfaces.size())
          << QString::number(recorder.candidates.size())
          << QString::number(recorder.devices.size())
          << QString::number(recorder.events.size())
          << QString::number(recorder.droppedEvents)
          << QString::number(recorder.bluetoothDevices.size());
    lines << QStringLiteral("# stats: ms|iface|cand|dev|ev|drop|bt");
    lines << joinLine(stats);

    emit diagnosticFinished(deviceId, lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}
