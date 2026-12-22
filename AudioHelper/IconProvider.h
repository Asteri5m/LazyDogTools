#ifndef ICONPROVIDER_H
#define ICONPROVIDER_H

/**
 * @file IconProvider.h
 * @author Asteri5m
 * @date 2026-12-19
 * @brief 文件/文件夹真实图标提供者（供 QML image://icon/<path> 使用）
 */

#include <QQuickImageProvider>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QIcon>

class IconProvider : public QQuickImageProvider
{
public:
    explicit IconProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        // id 为文件/文件夹路径
        if (id.isEmpty())
        {
            if (size) *size = QSize(1, 1);
            return QImage();
        }

        // requestedSize 已是物理像素尺寸（QML 侧按 sourceSize * devicePixelRatio 求得），
        // 缓存键需包含尺寸，避免同一图标被不同位置/尺寸请求时拿到不匹配分辨率的缓存
        const QSize target = requestedSize.isValid() ? requestedSize : QSize(32, 32);
        const QString key = QStringLiteral("%1@%2x%3")
                                .arg(id)
                                .arg(target.width())
                                .arg(target.height());

        // 缓存命中
        const auto it = mCache.constFind(key);
        if (it != mCache.constEnd())
        {
            if (size) *size = it.value().size();
            return it.value();
        }

        QFileInfo info(id);
        QIcon icon = mProvider.icon(info);

        // 显式使用 DPR 1.0：target 本身就是物理像素尺寸，若沿用默认行为
        // QIcon::pixmap() 会再按系统 DPR 放大，导致返回的纹理比 Image 实际需要的
        // 物理尺寸更大，被 Image 二次缩放后滚动时图标边缘会发虚/闪烁
        QImage image = icon.pixmap(target, 1.0).toImage();
        if (image.isNull())
        {
            if (size) *size = QSize(1, 1);
            return image;
        }
        image.setDevicePixelRatio(1.0);
        if (image.size() != target)
        {
            image = image.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            if (image.isNull())
            {
                if (size) *size = QSize(1, 1);
                return image;
            }
        }

        mCache.insert(key, image);
        if (size) *size = image.size();
        return image;
    }

private:
    QFileIconProvider mProvider;
    QHash<QString, QImage> mCache;
};

#endif // ICONPROVIDER_H
