#include "ui/CoverFlow.h"

#include "ui/CoverPainting.h"
#include "ui/ImageCache.h"
#include "ui/Selection.h"

#include <QApplication>
#include <QDrag>
#include <QDropEvent>
#include <QHelpEvent>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QToolTip>

namespace {

constexpr int Gap = 4;
constexpr int LabelWidth = 56;
constexpr int ScrollEdge = 32;
constexpr int ScrollStep = 14;
constexpr int ScrollIntervalMs = 30;

/// A group's games are listed under its title.
QString tooltip(const Item &item)
{
    QString text = item.title;
    for (const auto &game : item.group)
        text += QStringLiteral("\n  • ") + game.title;
    return text;
}

} // namespace

CoverFlow::CoverFlow(QWidget *parent)
    : QWidget(parent)
    , m_label(new QLabel(this))
{
    setAcceptDrops(true);
    setMouseTracking(true);
    setAttribute(Qt::WA_StyledBackground); // lets the stylesheet give rows a background
    m_label->setObjectName(QStringLiteral("tierLabel"));
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setCursor(Qt::PointingHandCursor);
    m_label->hide();
    m_scroll.setInterval(ScrollIntervalMs);
    connect(&m_scroll, &QTimer::timeout, this, &CoverFlow::scrollAtEdge);
    fitHeight();
}

void CoverFlow::setTier(const QString &tier)
{
    m_tier = tier;
    m_label->setText(tier);
    m_label->setToolTip(QStringLiteral("Show %1 as a list").arg(tier));
    m_label->setProperty("tier", tier); // picks the color in the stylesheet, which needs a fresh look at it
    m_label->style()->unpolish(m_label);
    m_label->style()->polish(m_label);
    m_label->setVisible(!tier.isEmpty());
    fitHeight();
}

void CoverFlow::setImages(ImageCache *images)
{
    m_images = images;
    connect(images, &ImageCache::loaded, this, [this](const QString &url) {
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items[i].imageUrl == url)
                update(coverRect(i));
        }
    });
}

void CoverFlow::setSelection(Selection *selection)
{
    m_selection = selection;
    connect(selection, &Selection::changed, this, qOverload<>(&QWidget::update));
}

void CoverFlow::setItems(const QList<Item> &items)
{
    m_items = items;
    m_pressed = -1;
    m_dragged = -1;
    fitHeight();
    update();
}

// ---------- Layout ----------

QRect CoverFlow::content() const
{
    return rect().adjusted((m_tier.isEmpty() ? 0 : LabelWidth) + Gap, Gap, -Gap, -Gap);
}

int CoverFlow::columns() const
{
    return qMax(1, (content().width() + Gap) / (CoverSize.width() + Gap));
}

QRect CoverFlow::coverRect(int index) const
{
    const QPoint cell(index % columns(), index / columns());
    return QRect(content().topLeft() + QPoint(cell.x() * (CoverSize.width() + Gap), cell.y() * (CoverSize.height() + Gap)), CoverSize);
}

int CoverFlow::coverAt(const QPoint &position) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (coverRect(i).contains(position))
            return i;
    }
    return -1;
}

QStringList CoverFlow::idsIn(const QRect &rect) const
{
    QStringList ids;
    for (int i = 0; i < m_items.size(); ++i) {
        if (coverRect(i).intersects(rect))
            ids.append(m_items[i].id);
    }
    return ids;
}

int CoverFlow::dropIndexAt(const QPoint &position) const
{
    const int count = int(m_items.size());
    const int lines = (count + columns() - 1) / columns();
    const QPoint p = position - content().topLeft();
    const int line = qBound(0, p.y() / (CoverSize.height() + Gap), qMax(0, lines - 1));
    const int step = CoverSize.width() + Gap;
    const int column = qBound(0, (p.x() + step / 2) / step, columns()); // nearest gap between covers
    return qMin(line * columns() + column, count);
}

void CoverFlow::fitHeight()
{
    const int lines = qMax(1, (int(m_items.size()) + columns() - 1) / columns());
    setFixedHeight(lines * (CoverSize.height() + Gap) + Gap);
    m_label->setGeometry(0, 0, LabelWidth, height());
}

void CoverFlow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fitHeight();
}

bool CoverFlow::onLabel(const QPoint &position) const
{
    return !m_tier.isEmpty() && m_label->geometry().contains(position);
}

QString CoverFlow::idAt(int index) const
{
    return index >= 0 && index < m_items.size() ? m_items[index].id : QString();
}

// ---------- Painting ----------

void CoverFlow::paintEvent(QPaintEvent *event)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(palette().color(QPalette::Text));
    for (int i = 0; i < m_items.size(); ++i) {
        const QRect rect = coverRect(i);
        if (!rect.intersects(event->rect()))
            continue; // also keeps covers that are scrolled away from loading early
        p.setOpacity(m_selection->isDragged(m_items[i].id) ? 0.25 : 1.0);
        const auto cover = m_images ? m_images->pixmap(m_items[i].imageUrl) : QPixmap();
        CoverPainting::drawCover(p, rect, cover, m_items[i].title);
        if (m_items[i].isGroup())
            CoverPainting::drawGroupBadge(p, rect);
        if (m_selection->contains(m_items[i].id)) {
            // A light line inside the highlight keeps it visible on covers of any color.
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(Qt::white, 1.5));
            p.drawRoundedRect(QRectF(rect).adjusted(3.5, 3.5, -3.5, -3.5), CoverPainting::Radius - 2, CoverPainting::Radius - 2);
            p.setPen(QPen(palette().color(QPalette::Highlight), 4));
            p.drawRoundedRect(QRectF(rect).adjusted(1, 1, -1, -1), CoverPainting::Radius, CoverPainting::Radius);
            p.setPen(palette().color(QPalette::Text));
        }
    }
    p.setOpacity(1.0);

    if (!m_dropActive)
        return;
    const QColor color = palette().color(QPalette::Highlight);
    // A bar in the gap. After the last cover of a full line, it belongs at that line's end.
    const bool lineEnd = m_dropIndex > 0 && (m_dropIndex == m_items.size() || m_dropIndex % columns() == 0);
    const QRect next = coverRect(m_dropIndex);
    const int x = lineEnd ? coverRect(m_dropIndex - 1).right() + 1 : next.left() - Gap;
    const int y = lineEnd ? coverRect(m_dropIndex - 1).top() : next.top();
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRect(x, y, Gap, CoverSize.height()), 2, 2);
}

bool CoverFlow::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (const int i = coverAt(help->pos()); i >= 0)
            QToolTip::showText(help->globalPos(), tooltip(m_items[i]), this, coverRect(i));
        else
            QToolTip::hideText();
        return true;
    }
    return QWidget::event(event);
}

// ---------- Mouse ----------

void CoverFlow::mousePressEvent(QMouseEvent *event)
{
    m_pressPosition = event->position().toPoint();
    m_labelPressed = event->button() == Qt::LeftButton && onLabel(m_pressPosition);
    if (m_labelPressed)
        return;
    m_pressed = event->button() == Qt::LeftButton && !(event->modifiers() & Qt::ShiftModifier) ? coverAt(m_pressPosition) : -1;
    if (event->button() == Qt::LeftButton && m_pressed < 0) {
        event->ignore(); // starts a selection box
        return;
    }
    m_pressToggles = event->modifiers() & Qt::ControlModifier;
    if (event->button() != Qt::LeftButton || m_pressToggles)
        return; // Ctrl+click waits for the release, in case it turns into a drag
    if (!m_selection->contains(idAt(m_pressed))) // a selected one may be about to drag the others along
        m_selection->selectOnly(idAt(m_pressed));
}

void CoverFlow::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint position = event->position().toPoint();
    if (m_pressed >= 0 && (position - m_pressPosition).manhattanLength() >= QApplication::startDragDistance())
        startDrag(m_pressed);
    else if (m_pressed < 0 && event->buttons() != Qt::NoButton)
        event->ignore();
    else if (coverAt(position) >= 0)
        setCursor(Qt::OpenHandCursor);
    else
        unsetCursor();
}

void CoverFlow::mouseReleaseEvent(QMouseEvent *event)
{
    if (std::exchange(m_labelPressed, false) && onLabel(event->position().toPoint())) {
        emit labelClicked();
        return;
    }
    const int pressed = std::exchange(m_pressed, -1);
    if (pressed < 0)
        event->ignore();
    if (pressed < 0 || event->button() != Qt::LeftButton || coverAt(event->position().toPoint()) != pressed)
        return;
    if (m_pressToggles)
        m_selection->toggle(idAt(pressed));
    else
        m_selection->selectOnly(idAt(pressed));
}

void CoverFlow::contextMenuEvent(QContextMenuEvent *event)
{
    const int i = coverAt(event->pos());
    if (i < 0)
        return;
    if (!m_selection->contains(idAt(i)))
        m_selection->selectOnly(idAt(i));
    emit menuRequested(idAt(i), event->globalPos());
}

// ---------- Drag and drop ----------

void CoverFlow::startDrag(int index)
{
    m_pressed = -1;
    QToolTip::hideText();

    // Pressing selected the cover if it wasn't already. With Ctrl, it joins the selection instead.
    if (!m_selection->contains(idAt(index)))
        m_selection->toggle(idAt(index));
    const QSet<QString> ids = m_selection->ids();
    m_dragged = ids.size() == 1 ? index : -1;
    m_selection->setDragged(ids);

    const QPixmap picture = CoverPainting::dragPicture(this, m_images ? m_images->pixmap(m_items[index].imageUrl) : QPixmap(), m_items[index].title, int(ids.size()));

    auto *data = new QMimeData;
    data->setData(CoverPainting::MimeType, QStringList(ids.begin(), ids.end()).join(u'\n').toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    drag->setPixmap(picture);
    drag->setHotSpot(m_pressPosition - coverRect(index).topLeft() + QPoint(CoverPainting::DragMargin, CoverPainting::DragMargin));
    drag->exec(Qt::MoveAction);

    m_dragged = -1;
    m_selection->setDragged({});
}

void CoverFlow::dragEnterEvent(QDragEnterEvent *event)
{
    if (!qobject_cast<CoverFlow *>(event->source()) || !event->mimeData()->hasFormat(CoverPainting::MimeType))
        return;
    dragTo(event->position().toPoint());
    m_scroll.start();
    event->acceptProposedAction();
}

void CoverFlow::dragMoveEvent(QDragMoveEvent *event)
{
    dragTo(event->position().toPoint());
    event->acceptProposedAction();
}

void CoverFlow::dragLeaveEvent(QDragLeaveEvent *)
{
    endDrop();
}

void CoverFlow::dropEvent(QDropEvent *event)
{
    const QStringList ids = QString::fromUtf8(event->mimeData()->data(CoverPainting::MimeType)).split(u'\n');
    dragTo(event->position().toPoint());
    auto *target = m_target.data();
    const int before = target->m_dropIndex;
    const bool staysPut = target->m_dragged >= 0 && (before == target->m_dragged || before == target->m_dragged + 1);
    event->acceptProposedAction();
    endDrop();
    if (staysPut)
        return;
    const QString beforeId = target->idAt(before);
    // After the drag has finished: handling this replaces the covers being dragged.
    QTimer::singleShot(0, target, [target, ids, beforeId] { emit target->dropped(ids, beforeId); });
}

QScrollArea *CoverFlow::scrollArea() const
{
    for (auto *w = parentWidget(); w; w = w->parentWidget()) {
        if (auto *area = qobject_cast<QScrollArea *>(w))
            return area;
    }
    return nullptr;
}

/// Takes the position from the drag's own events. QCursor::pos() can't be used here: on Wayland
/// it doesn't change during a drag.
void CoverFlow::dragTo(const QPoint &position)
{
    m_pointer = mapTo(scrollArea()->viewport(), position);
    aim();
}

/// Works out which flow is under the pointer and shows the drop there. Scrolling can bring another
/// flow there while the pointer is still, and then Qt goes on sending the drag's events to this one.
void CoverFlow::aim()
{
    auto *viewport = scrollArea()->viewport();
    CoverFlow *target = nullptr;
    for (auto *w = viewport->childAt(m_pointer); w && !target; w = w->parentWidget())
        target = qobject_cast<CoverFlow *>(w);
    if (!target)
        target = m_target ? m_target.data() : this; // in the gap between two rows
    if (m_target && m_target != target)
        m_target->hideDrop();
    m_target = target;
    target->showDropAt(target->mapFrom(viewport, m_pointer));
}

void CoverFlow::showDropAt(const QPoint &position)
{
    m_dropActive = true;
    m_dropIndex = dropIndexAt(position);
    update();
}

void CoverFlow::hideDrop()
{
    m_dropActive = false;
    m_dropIndex = -1;
    update();
}

void CoverFlow::endDrop()
{
    m_scroll.stop();
    if (m_target)
        m_target->hideDrop();
    m_target = nullptr;
}

void CoverFlow::scrollAtEdge()
{
    auto *area = scrollArea();
    const int y = m_pointer.y();
    const int step = y < ScrollEdge ? -ScrollStep : y > area->viewport()->height() - ScrollEdge ? ScrollStep : 0;
    auto *bar = area->verticalScrollBar();
    const int before = bar->value();
    bar->setValue(before + step);
    if (bar->value() != before) // the covers moved under the pointer
        aim();
}
