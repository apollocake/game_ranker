#pragma once

#include "core/Reviews.h"

#include <QWidget>

/// The line of review scores, from the worst game in the library to the best, with a bar for how
/// many games sit at each score and four anchors that mark the borders between the tiers. Anchors
/// can be dragged, or moved with the arrow keys (up and down pick another one). They can't cross.
class RankScale : public QWidget
{
    Q_OBJECT
public:
    explicit RankScale(QWidget *parent = nullptr);

    /// `labels`: the games come from Reviews::scoreByLabels(), so show Steam's labels, not percentages.
    void setGames(const QList<Reviews::Scored> &games, bool labels = false);
    void setBorders(const Reviews::Borders &borders);
    const Reviews::Borders &borders() const { return m_borders; }
    int active() const { return m_active; } ///< The border last touched: 0 is between S and A.

    QSize sizeHint() const override { return {640, 236}; }
    QSize minimumSizeHint() const override { return {420, 236}; }

signals:
    void changed(); ///< A border moved, or another one became active.

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QRect line() const;
    int xOf(double relative) const;
    int anchorNear(const QPoint &position) const; ///< -1 if there's none.
    void moveActive(double relative);

    QList<Reviews::Scored> m_games;
    bool m_labels = false;
    Reviews::Borders m_borders = Reviews::SuggestedBorders;
    int m_active = 0;
    bool m_dragging = false;
    int m_grabOffset = 0; ///< From the pointer to the anchor, so it doesn't jump when grabbed.
};
