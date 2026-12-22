/**
 * @file ToolModel.cpp
 * @author Asteri5m
 * @date 2025-02-07 17:28:58
 * @brief 工具的模版，建议所有的工具都继承此类
 */

#include "ToolModel.h"
#include <QDebug>

ToolModel::ToolModel(QObject *parent)
    : QObject { parent }
    , mTray(nullptr)
{
}

ToolModel::~ToolModel()
{
}

TrayList *ToolModel::getTray()
{
    return mTray;
}

void ToolModel::setTray(TrayList *tray)
{
    mTray = tray;
}

void ToolModel::showWindow()
{
    emit showWindowRequested();
}

void ToolModel::toolWindowClosed()
{
    emit closed();
}

void ToolModel::toolWindowEvent(const QString &type, const QString &context)
{
    qWarning() << "未处理事件, type:" << type << ", context:" << context;
}

void ToolModel::hotKeyEvent(const QString &event)
{
    qWarning() << "未处理事件:" << event;
}

void ToolModel::activate()
{
}

void ToolModel::deactivate()
{
}
