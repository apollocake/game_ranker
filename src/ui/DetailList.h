#pragma once

#include "core/GameDetails.h"

#include <QTimer>
#include <QWidget>

class DetailRow;
class ImageCache;
class QScrollArea;
class QVBoxLayout;
class Selection;

/// The rows of the detail view, in rank order. Games are selected and dragged like on the board.
/// It only shows the order and asks for changes; whoever handles that calls setItems() again.
class DetailList : public QWidget
{
    Q_OBJECT
public:
    explicit DetailList(QWidget *parent = nullptr);

    void setUp(ImageCache *covers, ImageCache *screenshots, Selection *selection); ///< Required.
    /// `items` is the whole tier; the ones in `shown` get a row.
    void setItems(const QList<Item> &items, const QList<Item> &shown);
    void setDetails(const QHash<QString, GameDetails> &details);

signals:
    void moveRequested(const QStringList &ids, const QString &beforeId); ///< To the end if `beforeId` is empty.
    void menuRequested(const QString &id, const QPoint &globalPosition);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    DetailRow *addRow();
    DetailRow *rowAt(const QPoint &position) const;
    int dropIndexAt(const QPoint &position) const;
    void showSelection();
    void orderTabs();
    void moveOne(DetailRow *row, int by);
    void startDrag(DetailRow *row);
    void dragTo(const QPoint &position);
    void endDrop();
    void scrollAtEdge();
    QScrollArea *scrollArea() const;

    ImageCache *m_covers = nullptr;
    ImageCache *m_screenshots = nullptr;
    Selection *m_selection = nullptr;
    QVBoxLayout *m_layout;
    QList<DetailRow *> m_rows;
    QList<Item> m_items;
    QHash<QString, GameDetails> m_details;

    QString m_pressed;
    QPoint m_pressPosition;
    bool m_pressToggles = false;
    int m_dropIndex = -1; ///< The row a drop would go above, or -1.
    QPoint m_pointer;     ///< During a drag, in the scroll area's viewport.
    QTimer m_scroll;
};
