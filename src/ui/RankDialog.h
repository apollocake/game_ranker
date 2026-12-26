#pragma once

#include "core/Reviews.h"

#include <QDialog>

#include <memory>

class ImageCache;
class QLabel;

namespace Ui {
class RankDialog;
}

/// Previews ranking by reviews: shows how many games each tier would get and lets the user move the
/// borders, either relative to the library or starting from Steam's labels. Changes nothing itself. Layout: RankDialog.ui (edit in Qt Designer).
class RankDialog : public QDialog
{
    Q_OBJECT
public:
    /// `games` and `labelled` are the same games from Reviews::score() and scoreByLabels(), and
    /// `borders` is for the first. `warning` says what ranking would replace; empty if there's nothing to lose.
    RankDialog(const QList<Reviews::Scored> &games, const Reviews::Borders &borders, const QList<Reviews::Scored> &labelled,
               bool useLabels, int withoutReviews, const QString &warning,
               ImageCache *images, QWidget *parent = nullptr);
    ~RankDialog() override;

    Reviews::Borders borders() const; ///< The ones relative to the library, even if labels are used.
    bool usesLabels() const;
    QMap<QString, QStringList> tiers() const;

private:
    void showMode();
    void showBorder();
    void showGame(QLabel *cover, QLabel *text, const QString &where, const Reviews::Scored *game);

    std::unique_ptr<Ui::RankDialog> m_ui;
    /// One way to rank. Each keeps its own borders, so switching back and forth loses nothing.
    struct Mode {
        QList<Reviews::Scored> games;
        Reviews::Borders borders;
    };
    Mode &mode() { return m_modes[usesLabels()]; }
    const Mode &mode() const { return m_modes[usesLabels()]; }

    std::array<Mode, 2> m_modes; ///< Relative to the library, then Steam's labels.
    ImageCache *m_images;
};
