#include "ui/SelectionBox.h"

#include "ui/CoverFlow.h"
#include "ui/Selection.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>

namespace {
constexpr int ScrollEdge = 32;
constexpr int ScrollStep = 14;
constexpr int ScrollIntervalMs = 30;
} // namespace

SelectionBox::SelectionBox(QScrollArea *area, Selection *selection)
    : QWidget(area->widget())
    , m_area(area)
    , m_selection(selection)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    hide();
    parentWidget()->installEventFilter(this);
    m_scroll.setInterval(ScrollIntervalMs);
    connect(&m_scroll, &QTimer::timeout, this, &SelectionBox::scrollAtEdge);
}

/// Sees the mouse events that the cover flows leave to their parent. After a press, Qt keeps
/// sending them the same way until the button is released, wherever the pointer goes.
bool SelectionBox::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            break;
        start(mouse->position().toPoint(), mouse->modifiers() & Qt::ControlModifier);
        return true;
    }
    case QEvent::MouseMove: {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (!m_active)
            break;
        if (!(mouse->buttons() & Qt::LeftButton)) // the release went missing
            stop();
        else
            stretchTo(mouse->position().toPoint());
        return true;
    }
    case QEvent::MouseButtonRelease:
        if (!m_active || static_cast<QMouseEvent *>(event)->button() != Qt::LeftButton)
            break;
        stop();
        return true;
    case QEvent::Hide:
        stop();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void SelectionBox::start(const QPoint &position, bool add)
{
    m_active = true;
    m_start = position;
    m_kept = add ? m_selection->ids() : QSet<QString>();
    stretchTo(position); // so a click alone works too
}

void SelectionBox::stretchTo(const QPoint &position)
{
    m_pointer = parentWidget()->mapTo(m_area->viewport(), position);
    const QRect box = QRect(m_start, position).normalized().intersected(parentWidget()->rect());
    QSet<QString> ids = m_kept;
    for (const auto *flow : parentWidget()->findChildren<CoverFlow *>()) {
        for (const auto &id : flow->idsIn(box.translated(-flow->mapTo(parentWidget(), QPoint()))))
            ids.insert(id);
    }
    m_selection->select(ids);

    setGeometry(box);
    if (isHidden() && (position - m_start).manhattanLength() >= QApplication::startDragDistance()) {
        raise();
        show();
        m_scroll.start();
    }
}

void SelectionBox::stop()
{
    m_active = false;
    m_scroll.stop();
    hide();
}

void SelectionBox::scrollAtEdge()
{
    const int step = m_pointer.y() < ScrollEdge ? -ScrollStep : m_pointer.y() > m_area->viewport()->height() - ScrollEdge ? ScrollStep : 0;
    auto *bar = m_area->verticalScrollBar();
    const int before = bar->value();
    bar->setValue(before + step);
    if (bar->value() != before) // the covers moved under the pointer
        stretchTo(parentWidget()->mapFrom(m_area->viewport(), m_pointer));
}

void SelectionBox::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    QColor color = palette().color(QPalette::Highlight);
    p.setPen(color);
    color.setAlphaF(0.25f);
    p.setBrush(color);
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}
