#ifndef BATTERYPROTOCOLS_H
#define BATTERYPROTOCOLS_H

/**
 * @file BatteryProtocols.h
 * @brief 电量助手协议适配层
 *
 * 将标准 HID、Razer、SinoWealth、2.4G 接收器及声明式协议族统一为适配器，
 * 供 BatteryMonitor 在枚举阶段按接口逐个匹配读取。新增协议只需实现
 * BatteryProtocolAdapter 并注册到 BatteryProtocolRegistry。
 */

#include <QByteArray>
#include <QList>
#include <QString>
#include <memory>

// 诊断事件钩子：由 BatteryMonitor 实现，未开启诊断时为空操作
void batteryDiagEvent(const QString &protocol, const QString &stage, bool ok, int result,
                      const QString &detail = QString(),
                      const QByteArray &request = QByteArray(),
                      const QByteArray &response = QByteArray());

namespace BatteryProtocols {

// 单个 HID 接口的上下文信息（来自已完成的 Windows HID 枚举）
struct Context {
    QString path;
    quint16 vendorId = 0;
    quint16 productId = 0;
    QString productName;
    QString friendlyName;
    quint16 usagePage = 0;
    quint16 usage = 0;
    int interfaceNumber = 0;
    int inputReportLength = 0;
    int outputReportLength = 0;
    int featureReportLength = 0;
    bool isBluetooth = false;
};

struct Result {
    int battery = -1;
    bool charging = false;
    bool chargingKnown = false;
    bool offline = false;            // 协议明确表明设备/接收器当前未连接、休眠或关机
    bool online = false;             // 协议判定的链路在线状态（onlineKnown 为 true 时有效）
    bool onlineKnown = false;
    QString protocol;                // 命中的协议/协议族名称，便于诊断与展示
    QString note;                    // 失败或跳过原因
    QString suggestedType;           // 协议声明的设备类型（mouse/keyboard/headset/gamepad/other）
    QString suggestedName;           // 协议声明的显示名称（可选）
    QString suggestedConnection;     // 协议声明的连接方式（2.4G / 蓝牙 / 有线）
};

class BatteryProtocolAdapter
{
public:
    virtual ~BatteryProtocolAdapter() = default;

    virtual QString name() const = 0;
    virtual bool matches(const Context &context) const = 0;
    virtual Result read(const Context &context) const = 0;
};

class BatteryProtocolRegistry
{
public:
    static BatteryProtocolRegistry &instance();

    void registerAdapter(const QString &name, std::shared_ptr<BatteryProtocolAdapter> adapter);
    Result read(const Context &context) const;
    QStringList adapterNames() const;

private:
    BatteryProtocolRegistry();
    struct Entry {
        QString name;
        std::shared_ptr<BatteryProtocolAdapter> adapter;
    };
    QList<Entry> mAdapters;
};

// 供枚举阶段判断 Razer 无线连接方式使用
int razerTransactionId(quint16 pid, const QString &productName);

} // namespace BatteryProtocols

// 声明式协议族数据（由 BatteryProtocolData.cpp 提供）
const char *batteryProtocolFamiliesJson();

#endif // BATTERYPROTOCOLS_H
