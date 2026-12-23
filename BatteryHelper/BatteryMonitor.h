#ifndef BATTERYMONITOR_H
#define BATTERYMONITOR_H

/**
 * @file BatteryMonitor.h
 * @brief 电量助手轮询：在独立线程中枚举 HID 设备并读取电量
 */

#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QTimer>

class BatteryMonitor : public QObject
{
    Q_OBJECT
public:
    explicit BatteryMonitor(QObject *parent = nullptr);
    ~BatteryMonitor();

public slots:
    void start();
    void stop();
    void poll();
    void diagnose(const QString &deviceId);

signals:
    void scanned(const QVariantList &devices);
    void diagnosticFinished(const QString &deviceId, const QVariantMap &report);

private:
    QTimer *mTimer = nullptr;
    bool mState = false;
};

#endif // BATTERYMONITOR_H
