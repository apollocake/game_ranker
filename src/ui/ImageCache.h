#pragma once

#include <QCache>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QSize>

class QNetworkAccessManager;

/// Downloads images on demand (disk-cached) and keeps scaled pixmaps in memory.
class ImageCache : public QObject
{
    Q_OBJECT
public:
    /// Scales images down to cover `size`, at double resolution. Keeps `capacity` of them in memory, and the files in `folder`
    /// in the app's cache, which must be its own.
    ImageCache(QSize size, int capacity, const QString &folder, QObject *parent = nullptr);

    /// Returns the pixmap if it's ready; otherwise starts loading it and returns a null pixmap.
    QPixmap pixmap(const QString &url);

signals:
    void loaded(const QString &url);

private:
    QNetworkAccessManager *m_nam;
    QSize m_size;
    QCache<QString, QPixmap> m_pixmaps;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
};
