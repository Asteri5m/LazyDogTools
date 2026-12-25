#ifndef BATTERYHELPER_H
#define BATTERYHELPER_H

/**
 * @file BatteryHelper.h
 * @brief 电量助手：监测无线鼠标/键盘/耳机/手柄电量并展示
 *
 * 同时作为 QML 后端的门面，提供偏好配置、设备列表查询、设备级配置、
 * 托盘图标绘制与低电量提醒。
 */

#include "models/ToolModel.h"
#include <QIcon>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QSqlDatabase>
#include <QVariantList>
#include <QVariantMap>

class QThread;
class BatteryMonitor;

struct BatteryDeviceInfo {
    QString id;          // 稳定设备标识（由 VID/PID + 名称/序列号生成）
    QString name;        // 设备原始名称
    QString type;        // mouse / keyboard / headset / gamepad / other
    QString connection;  // 2.4G / 蓝牙 / 有线
    QString vidpid;      // VID:PID
    QString path;        // 设备接口路径（用于展示与诊断）
    int battery = -1;    // 电量百分比，-1 表示未知
    bool online = false;
    bool unadapted = false; // 协议未适配，无法判断设备在线状态
};

class BatteryHelper : public ToolModel
{
    Q_OBJECT
    Q_PROPERTY(bool active READ isActive NOTIFY activeChanged)

public:
    explicit BatteryHelper(QObject *parent = nullptr);
    ~BatteryHelper();

public slots:
    void showWindow() override;
    void activate() override;
    void deactivate() override;

    // ============ QML 后端接口 ============

    // 偏好配置
    Q_INVOKABLE QString queryConfig(const QString &key) const;
    Q_INVOKABLE void setConfig(const QString &key, const QString &value);

    // 设备列表
    Q_INVOKABLE QVariantList devices() const;
    Q_INVOKABLE QVariantList floatingDevices() const;
    Q_INVOKABLE int deviceCount() const;
    Q_INVOKABLE QVariantMap device(int index) const;
    Q_INVOKABLE QVariantMap deviceData(const QString &id) const;
    Q_INVOKABLE QStringList deviceNames() const;
    Q_INVOKABLE QString deviceIdByName(const QString &name) const;
    // 已适配设备清单（读取内嵌 JSON 资源）
    Q_INVOKABLE QVariantMap supportedDevices() const;

    // 设备级配置
    Q_INVOKABLE QString deviceConfig(const QString &id, const QString &key,
                                     const QString &defaultValue = QString()) const;
    Q_INVOKABLE void setDeviceConfig(const QString &id, const QString &key, const QString &value);

    // 其他
    Q_INVOKABLE QStringList availableFonts() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void exportDiagnostic(const QString &deviceId);
    // 为反馈功能批量收集诊断数据（异步，完成后发出 feedbackDiagnosticsReady）
    Q_INVOKABLE void collectDiagnostics(const QStringList &deviceIds);
    // 为反馈功能收集全部设备（含被过滤设备）的诊断数据
    Q_INVOKABLE void collectAllDiagnostics();

    bool isActive() const { return mActive; }

signals:
    // 设备列表 / 设备配置变化
    void devicesChanged();
    // 偏好配置变化
    void configChanged(const QString &key, const QString &value);
    // 工具激活状态变化
    void activeChanged();
    // 诊断导出完成（成功时 filePath 为文件路径）
    void diagnosticExported(bool ok, const QString &filePath, const QString &message);
    // 反馈诊断数据收集完成：items 为 [{id, name, content}]
    void feedbackDiagnosticsReady(bool ok, const QVariantList &items, const QString &message);

private slots:
    void onDevicesScanned(const QVariantList &list);
    void onDiagnosticFinished(const QString &deviceId, const QString &text);

private:
    QSqlDatabase mdb;
    QMap<QString, QString> mDefaults;
    QList<BatteryDeviceInfo> mDevices;
    QSet<QString> mNotifiedLow;
    QHash<QString, QIcon> mTrayIconCache;
    QThread *mThread = nullptr;
    BatteryMonitor *mMonitor = nullptr;
    bool mActive = false;
    bool mDiagnosticPending = false;
    bool mFeedbackDiagActive = false;
    QStringList mFeedbackDiagQueue;
    QVariantList mFeedbackDiagItems;

    void initDefaults();
    bool initializeDatabase();
    QString displayName(const BatteryDeviceInfo &device) const;
    QString resolvedType(const BatteryDeviceInfo &device) const;
    int effectiveLowThreshold(const BatteryDeviceInfo &device) const;
    QVariantMap deviceToMap(const BatteryDeviceInfo &device) const;
    const BatteryDeviceInfo *pickTrayDevice() const;
    void updateTray();
    void restoreTray();
    void checkLowBattery();
    void startNextFeedbackDiagnostic();
    QIcon renderTrayIcon(const QString &style, int battery, const QString &type,
                         int lowThreshold);
};

#endif // BATTERYHELPER_H
