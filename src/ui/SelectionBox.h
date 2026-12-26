#pragma once

#include <QSet>
#include <QTimer>
#include <QWidget>

class QScrollArea;
class Selection;

/// The box that selects every cover it touches, in all the cover flows inside one scroll area.
/// Starts where a left press isn't handled by a flow: in empty space, or anywhere with Shift.
/// With Ctrl, it adds to the selection. Scrolls the area while the pointer is near its edge.
class SelectionBox : public QWidget
{
    Q_OBJECT
public:
    SelectionBox(QScrollArea *area, Selection *selection);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void start(const QPoint &position, bool add);
    void stretchTo(const QPoint &position);
    void stop();
    void scrollAtEdge();

    QScrollArea *m_area;
    Selection *m_selection;
    bool m_active = false;
    QPoint m_start;       ///< In the area's contents, so it stays put while they scroll.
    QPoint m_pointer;     ///< In the area's viewport, which doesn't move.
    QSet<QString> m_kept; ///< Selected before, and staying so.
    QTimer m_scroll;
};
