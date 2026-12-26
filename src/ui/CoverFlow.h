#pragma once

#include "core/Board.h"

#include <QList>
#include <QPointer>
#include <QTimer>
#include <QWidget>

class ImageCache;
class QLabel;
class QScrollArea;
class Selection;

/// Game covers laid out left to right, wrapping onto new lines. Used for each tier row and for the
/// tray. Covers can be dragged within a flow and between flows, several at once if they're selected
/// with Ctrl+click; names show only as tooltips.
/// Presses next to the covers, or with Shift, are left to the parent: see SelectionBox.
/// The widget sets its own height to fit its covers.
class CoverFlow : public QWidget
{
    Q_OBJECT
    /// "S", "A"... draws the tier's label on the left (style: QLabel#tierLabel[tier="S"]).
    /// Empty for the tray.
    Q_PROPERTY(QString tier READ tier WRITE setTier)
public:
    static constexpr QSize CoverSize{112, 52};

    explicit CoverFlow(QWidget *parent = nullptr);

    QString tier() const { return m_tier; }
    void setTier(const QString &tier);
    void setImages(ImageCache *images);
    void setSelection(Selection *selection); ///< Required, shared by all flows.
    void setItems(const QList<Item> &items);
    QStringList idsIn(const QRect &rect) const; ///< The covers that touch `rect`.

signals:
    /// Covers were dropped here, just before `beforeId`, or at the end if that's empty.
    void dropped(const QStringList &ids, const QString &beforeId);
    /// A cover was right-clicked. It's part of the selection by then.
    void menuRequested(const QString &id, const QPoint &globalPosition);
    void labelClicked();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QRect content() const;
    int columns() const;
    QRect coverRect(int index) const;
    int coverAt(const QPoint &position) const; ///< -1 if there's none.
    int dropIndexAt(const QPoint &position) const;
    void fitHeight();
    void startDrag(int index);
    QScrollArea *scrollArea() const;
    void dragTo(const QPoint &position);
    void aim();
    void showDropAt(const QPoint &position);
    void hideDrop();
    void scrollAtEdge();
    void endDrop();
    QString idAt(int index) const;
    bool onLabel(const QPoint &position) const;

    QString m_tier;
    QLabel *m_label;
    ImageCache *m_images = nullptr;
    Selection *m_selection = nullptr;
    QList<Item> m_items;

    int m_pressed = -1;
    QPoint m_pressPosition;
    bool m_labelPressed = false;
    bool m_pressToggles = false; ///< Pressed with Ctrl.
    int m_dragged = -1;   ///< Own cover being dragged alone.
    int m_dropIndex = -1; ///< Where a drop would go.
    bool m_dropActive = false;
    // While a drag is over this flow:
    QTimer m_scroll;    ///< Scrolls the surrounding area while near its edge.
    QPoint m_pointer;   ///< In the scroll area's viewport, which stays put while its contents scroll.
    QPointer<CoverFlow> m_target; ///< The flow under the pointer: another one, if it scrolled there.
};
