#include "ui/CoverPainting.h"

#include "ui/CoverFlow.h"

#include <QPainter>
#include <QPainterPath>
#include <QWidget>

namespace CoverPainting {

void drawCover(QPainter &p, const QRect &rect, const QPixmap &cover, const QString &title)
{
    QPainterPath shape;
    shape.addRoundedRect(rect, Radius, Radius);
    p.save();
    p.setClipPath(shape, Qt::IntersectClip);
    if (cover.isNull()) { // still loading, or there's no image: the name is all there is to go by
        p.fillRect(rect, p.pen().color().lightness() > 128 ? QColor(70, 70, 74) : QColor(205, 205, 210));
        p.drawText(rect.adjusted(4, 2, -4, -2), Qt::AlignCenter | Qt::TextWordWrap, title);
    } else {
        const QSizeF size = QSizeF(rect.size()).scaled(QSizeF(cover.size()), Qt::KeepAspectRatio);
        const QPointF corner((cover.width() - size.width()) / 2, (cover.height() - size.height()) / 2);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap(QRectF(rect), cover, QRectF(corner, size));
    }
    p.restore();
}

void drawGroupBadge(QPainter &p, const QRect &cover)
{
    const QRect badge(cover.right() - 20, cover.top() + 4, 17, 17);
    p.save();
    p.setPen(QPen(Qt::white, 1));
    p.setBrush(QColor(25, 25, 28, 225));
    p.drawRoundedRect(badge, 4, 4);
    QFont font = p.font();
    font.setBold(true);
    font.setPixelSize(12);
    p.setFont(font);
    p.drawText(badge, Qt::AlignCenter, QStringLiteral("G"));
    p.restore();
}

QPixmap dragPicture(const QWidget *from, const QPixmap &cover, const QString &title, int count)
{
    const QSize size = CoverFlow::CoverSize;
    QPixmap picture((size + QSize(DragMargin, DragMargin) * 2) * from->devicePixelRatio());
    picture.setDevicePixelRatio(from->devicePixelRatio());
    picture.fill(Qt::transparent);
    QPainter p(&picture);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect front(QPoint(DragMargin, DragMargin), size);
    p.setOpacity(0.85);
    for (int behind = qMin(2, count - 1); behind > 0; --behind) {
        p.setPen(QPen(Qt::white, 1));
        p.setBrush(QColor(90, 90, 95));
        p.drawRoundedRect(front.translated(behind * 4, behind * 4), Radius, Radius);
    }
    p.setPen(from->palette().color(QPalette::Text));
    drawCover(p, front, cover, title);
    if (count > 1) {
        const QString number = QString::number(count);
        QFont bold = from->font();
        bold.setBold(true);
        p.setFont(bold);
        p.setOpacity(1.0);
        const int width = qMax(20, p.fontMetrics().horizontalAdvance(number) + 12);
        const QRect badge(front.right() - width / 2 - 2, 0, width, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(from->palette().color(QPalette::Highlight));
        p.drawRoundedRect(badge, 10, 10);
        p.setPen(from->palette().color(QPalette::HighlightedText));
        p.drawText(badge, Qt::AlignCenter, number);
    }
    return picture;
}

} // namespace CoverPainting
