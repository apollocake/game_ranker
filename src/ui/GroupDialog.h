#pragma once

#include "core/Board.h"

#include <QDialog>

#include <memory>

class ImageCache;
class QRadioButton;
class QToolButton;

namespace Ui {
class GroupDialog;
}

/// Creates or edits a group: which games are in it, which one's cover stands for it, and its name.
/// Layout: GroupDialog.ui (edit in Qt Designer).
class GroupDialog : public QDialog
{
    Q_OBJECT
public:
    /// What to do with the group once the dialog is accepted.
    enum Outcome { Save, Ungroup };

    /// `games` can be grouped, `main` is the one to start with. Pass the current `title` of an
    /// existing group, or nothing for a new one.
    GroupDialog(const QList<Game> &games, const QString &main, const QString &title, ImageCache *images, QWidget *parent = nullptr);
    ~GroupDialog() override;

    Outcome outcome() const { return m_outcome; }
    QStringList games() const; ///< Main game first.
    QString title() const;

private:
    struct Row {
        Game game;
        QWidget *widget;
        QRadioButton *choose;
        QToolButton *remove;
    };

    void addRow(const Game &game, bool isMain);
    void removeRow(const QString &id);
    void mainChanged();
    void showCovers();
    const Game &mainGame() const;

    std::unique_ptr<Ui::GroupDialog> m_ui;
    ImageCache *m_images;
    QList<Row> m_rows;
    bool m_ownTitle = false; ///< The user typed a name, so it no longer follows the main game.
    Outcome m_outcome = Save;
};
