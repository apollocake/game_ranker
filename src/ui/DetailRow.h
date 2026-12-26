#pragma once

#include "core/GameDetails.h"

#include <QFrame>
#include <QLabel>

class ImageCache;
class PictureBox;
class QScrollArea;
class QToolButton;

/// A label that shortens its text to the room it gets, with all of it in the tooltip.
class ElidedLabel : public QLabel
{
    Q_OBJECT
public:
    explicit ElidedLabel(const QString &name, QWidget *parent = nullptr);
    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *event) override;
};

/// One game, or group, in the detail view, with its screenshots on the right. Clicks and drags on it are handled by DetailList.
class DetailRow : public QFrame
{
    Q_OBJECT
public:
    /// The full size of Steam's cover art. GOG's is larger, in the same shape.
    static constexpr QSize CoverSize{460, 215};
    static constexpr QSize ScreenshotSize{348, 196}; ///< Leaves room for a scroll bar next to the cover.

    DetailRow(ImageCache *covers, ImageCache *screenshots, QWidget *parent = nullptr);

    /// `rank` counts from 1, out of `ranks`.
    void setContent(const Item &item, int rank, int ranks, const std::optional<GameDetails> &details);
    void setSelected(bool selected);

    const Item &item() const { return m_item; }
    PictureBox *cover() const { return m_cover; }
    QWidgetList tabStops() const; ///< What Tab goes through, in order.

signals:
    void moveRequested(int by); ///< -1 is up one rank.

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Item m_item;
    bool m_selected = false;
    ImageCache *m_images;
    QLabel *m_rank;
    PictureBox *m_cover;
    QToolButton *m_up;
    QToolButton *m_down;
    QLabel *m_title;
    ElidedLabel *m_facts; ///< Store, year and developer.
    ElidedLabel *m_genres;
    ElidedLabel *m_reviews;
    ElidedLabel *m_group; ///< The other games, if it's a group.
    QScrollArea *m_strip; ///< Screenshots.
    QStringList m_urls;
};
