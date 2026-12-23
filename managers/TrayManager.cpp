/**
 * @file TrayManager.cpp
 * @author Asteri5m
 * @date 2025-02-07 15:19:20
 * @brief 托盘单例，封装QSystemTrayIcon用于全局调用
 */

#include "TrayManager.h"

TrayManager::TrayManager(QObject *parent)
    : QObject(parent),
    mTrayIcon(new QSystemTrayIcon(this)),
    mTrayMenu(new QMenu()),
    mDefaultIcon(QIcon(":/ico/favicon.ico")),
    mAuxShown(false)
{
    // 设置托盘图标
    mTrayIcon->setIcon(mDefaultIcon);
    mMainIconKey = mDefaultIcon.cacheKey();
    mTrayIcon->setToolTip("LazyDogTools");
    mMainTooltip = QStringLiteral("LazyDogTools");
    mTrayIcon->setContextMenu(mTrayMenu);
    mTrayIcon->show();
}

TrayManager& TrayManager::instance()
{
    static TrayManager instance;
    return instance;
}

void TrayManager::addMenuItem(const QString& name, std::function<void()> callback, QMenu* parentMenu, const QIcon& icon)
{
    QMenu* menu = parentMenu ? parentMenu : mTrayMenu;
    QAction* action = new QAction(icon, name, menu);

    if (callback) {
        connect(action, &QAction::triggered, this, [callback]() {
            callback();
        });
    }

    menu->addAction(action);
}

/**
 * @brief 设置托盘图标的主操作（左键双击回调）
 * @param callback 当用户左键双击托盘图标时执行的回调函数
 */
void TrayManager::setMainAction(std::function<void ()> callback)
{

    connect(mTrayIcon, &QSystemTrayIcon::activated, this, [callback](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick) {
            callback();
        }
    });
}

QMenu* TrayManager::addSubMenu(const QString& name, QMenu* parentMenu, const QIcon& icon)
{
    QMenu* menu = parentMenu ? parentMenu : mTrayMenu;
    QMenu* subMenu = new QMenu(name, menu);
    subMenu->setIcon(icon);
    menu->addMenu(subMenu);
    return subMenu;
}

void TrayManager::addSeparator(QMenu* parentMenu)
{
    QMenu* menu = parentMenu ? parentMenu : mTrayMenu;
    menu->addSeparator();
}

void TrayManager::clear()
{
    mTrayMenu->clear();
}

void TrayManager::setMainIcon(const QIcon &icon, const QString &tooltip)
{
    const QIcon actual = icon.isNull() ? mDefaultIcon : icon;
    const qint64 key = actual.cacheKey();
    if (key != mMainIconKey) {
        mTrayIcon->setIcon(actual);
        mMainIconKey = key;
    }
    if (!tooltip.isEmpty() && tooltip != mMainTooltip) {
        mTrayIcon->setToolTip(tooltip);
        mMainTooltip = tooltip;
    }
}

void TrayManager::showAuxiliaryIcon(const QIcon &icon, const QString &tooltip)
{
    setAuxiliaryIcons({ AuxiliaryTrayItem{ icon, tooltip } });
}

void TrayManager::setAuxiliaryIcons(const QList<AuxiliaryTrayItem> &items)
{
    // 按需创建并复用独立托盘图标
    while (mAuxIcons.size() < items.size()) {
        QSystemTrayIcon *icon = new QSystemTrayIcon(this);
        connect(icon, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
            if ((reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                    && mAuxAction)
                mAuxAction();
        });
        mAuxIcons.append(icon);
        mAuxIconKeys.append(0);
        mAuxTooltips.append(QString());
    }

    for (int i = 0; i < mAuxIcons.size(); ++i) {
        QSystemTrayIcon *auxIcon = mAuxIcons.at(i);
        if (i < items.size()) {
            const QIcon &icon = items.at(i).icon;
            const qint64 key = icon.isNull() ? 0 : icon.cacheKey();
            if (key != mAuxIconKeys.at(i)) {
                auxIcon->setIcon(icon);
                mAuxIconKeys[i] = key;
            }
            if (items.at(i).tooltip != mAuxTooltips.at(i)) {
                auxIcon->setToolTip(items.at(i).tooltip);
                mAuxTooltips[i] = items.at(i).tooltip;
            }
            if (!auxIcon->isVisible())
                auxIcon->show();
        } else if (auxIcon->isVisible()) {
            auxIcon->hide();
        }
    }
    mAuxShown = !items.isEmpty();
}

void TrayManager::hideAuxiliaryIcon()
{
    setAuxiliaryIcons({});
}

void TrayManager::setAuxiliaryAction(std::function<void()> callback)
{
    mAuxAction = callback;
}

void TrayManager::showMessage(const QString &title, const QString &msg, const QIcon &icon, int msecs)
{
    QSystemTrayIcon *source = (mAuxShown && !mAuxIcons.isEmpty()) ? mAuxIcons.first() : mTrayIcon;
    source->showMessage(title, msg, icon, msecs);
}

void TrayManager::showMessage(const QString &title, const QString &msg, QSystemTrayIcon::MessageIcon icon, int msecs)
{
    QSystemTrayIcon *source = (mAuxShown && !mAuxIcons.isEmpty()) ? mAuxIcons.first() : mTrayIcon;
    source->showMessage(title, msg, icon, msecs);
}
