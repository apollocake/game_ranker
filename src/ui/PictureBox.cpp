#include "ui/PictureBox.h"

#include "ui/CoverPainting.h"
#include "ui/ImageCache.h"

#include <QPainter>

PictureBox::PictureBox(QSize size, ImageCache *images, QWidget *parent)
    : QWidget(parent)
    , m_images(images)
{
    setFixedSize(size);
    connect(images, &ImageCache::loaded, this, [this](const QString &url) {
        if (url == m_url)
            update();
    });
}

void PictureBox::setPicture(const QString &url, const QString &title, bool isGroup)
{
    m_url = url;
    m_title = title;
    m_isGroup = isGroup;
    update();
}

QPixmap PictureBox::pixmap() const
{
    return m_images->pixmap(m_url);
}

void PictureBox::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(palette().color(QPalette::Text));
    CoverPainting::drawCover(p, rect(), pixmap(), m_title);
    if (m_isGroup)
        CoverPainting::drawGroupBadge(p, rect());
}
