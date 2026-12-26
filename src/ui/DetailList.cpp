#include "ui/DetailList.h"

#include "ui/CoverFlow.h"
#include "ui/CoverPainting.h"
#include "ui/DetailRow.h"
#include "ui/PictureBox.h"
#include "ui/Selection.h"

#include <QApplication>
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

namespace {
constexpr int Gap = 4;
constexpr int ScrollEdge = 60;
constexpr int ScrollStep = 30;
constexpr int ScrollIntervalMs = 30;
} // namespace

DetailList::DetailList(QWidget *parent)
    : QWidget(parent)
    , m_layout(new QVBoxLayout(this))
{
    setAcceptDrops(true);
    m_layout->setContentsMargins(0, Gap, 0, Gap);
    m_layout->setSpacing(Gap);
    m_layout->addStretch();
    m_scroll.setInterval(ScrollIntervalMs);
    connect(&m_scroll, &QTimer::timeout, this, &DetailList::scrollAtEdge);
}

void DetailList::setUp(ImageCache *covers, ImageCache *screenshots, Selection *selection)
{
    m_covers = covers;
    m_screenshots = screenshots;
    m_selection = selection;
    connect(selection, &Selection::changed, this, &DetailList::showSelection);
}

// ---------- Rows ----------

DetailRow *DetailList::addRow()
{
    auto *row = new DetailRow(m_covers, m_screenshots, this);
    connect(row, &DetailRow::moveRequested, this, [this, row](int by) { moveOne(row, by); });
    return row;
}

void DetailList::setItems(const QList<Item> &items, const QList<Item> &shown)
{
    m_items = items;
    // Rows stay with their game, so focus, scrolled screenshots and loaded pictures survive a move.
    QHash<QString, DetailRow *> old;
    for (auto *row : std::as_const(m_rows))
        old.insert(row->item().id, row);
    m_rows.clear();
    QHash<QString, int> ranks;
    for (const auto &item : items)
        ranks.insert(item.id, int(ranks.size()) + 1);
    for (const auto &item : shown) {
        auto *row = old.take(item.id);
        if (!row)
            row = addRow();
        const auto known = m_details.constFind(item.id);
        row->setContent(item, ranks.value(item.id), int(items.size()), known == m_details.cend() ? std::nullopt : std::optional(*known));
        const int index = int(m_rows.size());
        if (m_layout->indexOf(row) != index)
            m_layout->insertWidget(index, row);
        m_rows.append(row);
    }
    for (auto *row : std::as_const(old)) {
        m_layout->removeWidget(row);
        row->hide();
        row->deleteLater(); // it may be the one that asked for this
    }
    orderTabs();
    showSelection();
}

void DetailList::setDetails(const QHash<QString, GameDetails> &details)
{
    m_details = details;
    QHash<QString, int> ranks;
    for (const auto &item : std::as_const(m_items))
        ranks.insert(item.id, int(ranks.size()) + 1);
    for (auto *row : std::as_const(m_rows)) {
        const Item item = row->item();
        if (const auto known = m_details.constFind(item.id); known != m_details.cend())
            row->setContent(item, ranks.value(item.id), int(m_items.size()), *known);
    }
}

void DetailList::showSelection()
{
    for (auto *row : std::as_const(m_rows))
        row->setSelected(m_selection->contains(row->item().id));
}

/// Makes Tab follow the rows as they are on screen. By itself it goes by when they were made.
void DetailList::orderTabs()
{
    QWidget *last = nullptr;
    for (auto *row : std::as_const(m_rows)) {
        for (auto *stop : row->tabStops()) {
            if (last)
                setTabOrder(last, stop);
            last = stop;
        }
    }
}

void DetailList::moveOne(DetailRow *row, int by)
{
    // One rank in the whole tier, also when a search hides some of it.
    const QString id = row->item().id;
    const auto at = std::find_if(m_items.cbegin(), m_items.cend(), [&](const Item &item) { return item.id == id; }) - m_items.cbegin();
    if (at + by < 0 || at + by >= m_items.size())
        return;
    const auto before = by < 0 ? at - 1 : at + 2;
    const QString beforeId = before < m_items.size() ? m_items[before].id : QString();
    // Only the rows move, not the view. It would if a button that gets disabled at the top or bottom
    // passed its focus on.
    auto *bar = scrollArea()->verticalScrollBar();
    const int position = bar->value();
    emit moveRequested({id}, beforeId);
    bar->setValue(position);
}

DetailRow *DetailList::rowAt(const QPoint &position) const
{
    for (auto *row : m_rows) {
        if (row->geometry().contains(position))
            return row;
    }
    return nullptr;
}

void DetailList::paintEvent(QPaintEvent *)
{
    if (m_dropIndex < 0 || m_rows.isEmpty())
        return;
    const int y = m_dropIndex < m_rows.size() ? m_rows[m_dropIndex]->y() - Gap : m_rows.last()->geometry().bottom() + 1;
    QPainter p(this);
    p.fillRect(0, y, width(), Gap, palette().color(QPalette::Highlight));
}

// ---------- Mouse ----------
// Presses on a row's text and cover come here, because labels leave them to their parents.

void DetailList::mousePressEvent(QMouseEvent *event)
{
    m_pressPosition = event->position().toPoint();
    m_pressed.clear();
    if (event->button() != Qt::LeftButton)
        return;
    const auto *row = rowAt(m_pressPosition);
    if (!row) {
        m_selection->clear();
        return;
    }
    m_pressed = row->item().id;
    m_pressToggles = event->modifiers() & Qt::ControlModifier;
    if (!m_pressToggles && !m_selection->contains(m_pressed)) // a selected one may be about to drag the others along
        m_selection->selectOnly(m_pressed);
}

void DetailList::mouseMoveEvent(QMouseEvent *event)
{
    if (m_pressed.isEmpty() || (event->position().toPoint() - m_pressPosition).manhattanLength() < QApplication::startDragDistance())
        return;
    const QString pressed = std::exchange(m_pressed, {});
    for (auto *row : std::as_const(m_rows)) {
        if (row->item().id == pressed) {
            startDrag(row);
            return;
        }
    }
}

void DetailList::mouseReleaseEvent(QMouseEvent *event)
{
    const QString pressed = std::exchange(m_pressed, {});
    const auto *row = rowAt(event->position().toPoint());
    if (pressed.isEmpty() || !row || row->item().id != pressed)
        return;
    if (m_pressToggles)
        m_selection->toggle(pressed);
    else
        m_selection->selectOnly(pressed);
}

void DetailList::contextMenuEvent(QContextMenuEvent *event)
{
    const auto *row = rowAt(event->pos());
    if (!row)
        return;
    const QString id = row->item().id;
    if (!m_selection->contains(id))
        m_selection->selectOnly(id);
    emit menuRequested(id, event->globalPos());
}

// ---------- Drag and drop ----------

void DetailList::startDrag(DetailRow *row)
{
    if (!m_selection->contains(row->item().id))
        m_selection->toggle(row->item().id);
    const QStringList ids = m_selection->ids().values();
    auto *data = new QMimeData;
    data->setData(CoverPainting::MimeType, ids.join(u'\n').toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    drag->setPixmap(CoverPainting::dragPicture(this, row->cover()->pixmap(), row->item().title, int(ids.size())));
    drag->setHotSpot({CoverPainting::DragMargin + CoverFlow::CoverSize.width() / 2, CoverPainting::DragMargin + CoverFlow::CoverSize.height() / 2});
    drag->exec(Qt::MoveAction);
    endDrop();
}

void DetailList::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->source() != this || !event->mimeData()->hasFormat(CoverPainting::MimeType))
        return;
    dragTo(event->position().toPoint());
    m_scroll.start();
    event->acceptProposedAction();
}

void DetailList::dragMoveEvent(QDragMoveEvent *event)
{
    dragTo(event->position().toPoint());
    event->acceptProposedAction();
}

void DetailList::dragLeaveEvent(QDragLeaveEvent *)
{
    endDrop();
}

void DetailList::dropEvent(QDropEvent *event)
{
    const QStringList ids = QString::fromUtf8(event->mimeData()->data(CoverPainting::MimeType)).split(u'\n');
    dragTo(event->position().toPoint());
    const QString beforeId = m_dropIndex < m_rows.size() ? m_rows[m_dropIndex]->item().id : QString();
    event->acceptProposedAction();
    endDrop();
    // After the drag has finished: handling this rearranges the rows.
    QTimer::singleShot(0, this, [this, ids, beforeId] { emit moveRequested(ids, beforeId); });
}

int DetailList::dropIndexAt(const QPoint &position) const
{
    int index = 0;
    while (index < m_rows.size() && position.y() > m_rows[index]->geometry().center().y())
        ++index;
    return index;
}

/// The position comes from the drag's own events: on Wayland, QCursor::pos() stands still during one.
void DetailList::dragTo(const QPoint &position)
{
    m_pointer = mapTo(scrollArea()->viewport(), position);
    m_dropIndex = dropIndexAt(position);
    update();
}

void DetailList::endDrop()
{
    m_scroll.stop();
    m_dropIndex = -1;
    update();
}

void DetailList::scrollAtEdge()
{
    auto *area = scrollArea();
    const int step = m_pointer.y() < ScrollEdge ? -ScrollStep : m_pointer.y() > area->viewport()->height() - ScrollEdge ? ScrollStep : 0;
    auto *bar = area->verticalScrollBar();
    const int before = bar->value();
    bar->setValue(before + step);
    if (bar->value() != before) // the rows moved under the pointer
        dragTo(mapFrom(area->viewport(), m_pointer));
}

QScrollArea *DetailList::scrollArea() const
{
    return qobject_cast<QScrollArea *>(parentWidget()->parentWidget());
}
