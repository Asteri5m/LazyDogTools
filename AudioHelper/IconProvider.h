#ifndef ICONPROVIDER_H
#define ICONPROVIDER_H

/**
 * @file IconProvider.h
 * @author Asteri5m
 * @date 2026-12-19
 * @brief 文件/文件夹真实图标提供者（供 QML image://icon/<path> 使用）
 */

#include <QQuickImageProvider>
#include <QFileInfo>
#include <QDir>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QSize>
#include <QString>
#include <QStringList>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#endif

// 图标线程安全缓存：异步图片提供器与后台预加载任务共享
namespace IconCache {

inline QMutex &mutex()
{
    static QMutex m;
    return m;
}

inline QHash<QString, QImage> &images()
{
    static QHash<QString, QImage> cache;
    return cache;
}

inline QString cacheKey(const QString &id, const QSize &target)
{
    return QStringLiteral("%1@%2x%3")
            .arg(id)
            .arg(target.width())
            .arg(target.height());
}

inline QImage loadIcon(const QString &id, const QSize &target)
{
    if (id.isEmpty())
        return QImage();

    const QSize size = (target.isValid() && target.width() > 0 && target.height() > 0)
            ? target : QSize(32, 32);
    const QString key = cacheKey(id, size);

    {
        QMutexLocker locker(&mutex());
        const auto it = images().constFind(key);
        if (it != images().constEnd())
            return it.value();
    }

    QImage image;
#ifdef Q_OS_WIN
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool shouldUninitialize = SUCCEEDED(comResult);

    const QFileInfo info(id);
    QString queryPath = QDir::toNativeSeparators(id);
    DWORD attributes = 0;
    UINT flags = SHGFI_ICON | (size.width() > 16 ? SHGFI_LARGEICON : SHGFI_SMALLICON);
    if (!info.exists()) {
        flags |= SHGFI_USEFILEATTRIBUTES;
        attributes = info.isDir() ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
        if (queryPath.isEmpty())
            queryPath = QDir::toNativeSeparators(info.fileName());
        if (queryPath.isEmpty())
            queryPath = QStringLiteral("file");
    }

    if (!queryPath.isEmpty()) {
        SHFILEINFOW sfi{};
        if (SHGetFileInfoW(reinterpret_cast<LPCWSTR>(queryPath.utf16()),
                           attributes, &sfi, sizeof(sfi), flags) && sfi.hIcon) {
            image = QImage::fromHICON(sfi.hIcon);
            DestroyIcon(sfi.hIcon);
        }
    }

    // 退化兜底：使用系统通用文件/文件夹图标
    if (image.isNull()) {
        SHSTOCKICONINFO sii{};
        sii.cbSize = sizeof(sii);
        const SHSTOCKICONID stockId = info.isDir() ? SIID_FOLDER : SIID_DOCNOASSOC;
        const UINT stockFlags = SHGSI_ICON
                | (size.width() > 16 ? SHGSI_LARGEICON : SHGSI_SMALLICON);
        if (SUCCEEDED(SHGetStockIconInfo(stockId, stockFlags, &sii)) && sii.hIcon) {
            image = QImage::fromHICON(sii.hIcon);
            DestroyIcon(sii.hIcon);
        }
    }

    if (shouldUninitialize)
        CoUninitialize();
#endif

    if (image.isNull())
        return QImage();

    image.setDevicePixelRatio(1.0);
    if (image.size() != size)
        image = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (image.isNull())
        return QImage();

    {
        QMutexLocker locker(&mutex());
        images().insert(key, image);
    }
    return image;
}

inline void preload(const QStringList &paths, const QSize &target)
{
    for (const QString &path : paths)
        loadIcon(path, target);
}

} // namespace IconCache

class IconProvider : public QQuickImageProvider
{
public:
    explicit IconProvider()
        : QQuickImageProvider(QQuickImageProvider::Image,
                              QQuickImageProvider::ForceAsynchronousImageLoading)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        // requestedSize 已是物理像素尺寸（QML 侧按 sourceSize * devicePixelRatio 求得），
        // 缓存键包含尺寸，避免不同尺寸请求复用到不匹配分辨率的纹理
        const QSize target = (requestedSize.isValid() && requestedSize.width() > 0
                              && requestedSize.height() > 0)
                ? requestedSize : QSize(32, 32);
        const QImage image = IconCache::loadIcon(id, target);
        if (size)
            *size = image.isNull() ? QSize(1, 1) : image.size();
        return image;
    }
};

#endif // ICONPROVIDER_H
