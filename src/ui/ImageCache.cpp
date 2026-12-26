#include "ui/ImageCache.h"

#include "core/Http.h"

#include <QDir>
#include <QImage>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QStandardPaths>

ImageCache::ImageCache(QSize size, int capacity, const QString &folder, QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_size(size)
    , m_pixmaps(capacity)
{
    auto *disk = new QNetworkDiskCache(this);
    disk->setCacheDirectory(QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation))
                                .filePath(folder));
    disk->setMaximumCacheSize(200 * 1024 * 1024);
    m_nam->setCache(disk);
}

QPixmap ImageCache::pixmap(const QString &url)
{
    if (url.isEmpty() || m_failed.contains(url))
        return {};
    if (auto *p = m_pixmaps.object(url))
        return *p;
    if (m_pending.contains(url))
        return {};

    m_pending.insert(url);
    auto request = Http::request(QUrl(url));
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::PreferCache);
    auto *reply = m_nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        reply->deleteLater();
        m_pending.remove(url);
        QImage image;
        if (reply->error() != QNetworkReply::NoError || !image.loadFromData(reply->readAll())) {
            m_failed.insert(url);
            return;
        }
        const qreal dpr = 2.0; // render sharp on HiDPI screens
        // Smaller ones stay as they are: enlarging them here would only blur them.
        if (image.width() > m_size.width() * dpr && image.height() > m_size.height() * dpr)
            image = image.scaled(m_size * dpr, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        auto scaled = QPixmap::fromImage(image);
        m_pixmaps.insert(url, new QPixmap(scaled));
        emit loaded(url);
    });
    return {};
}
