#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct Game {
    QString id; ///< "<store>:<storeId>"
    QString store;
    QString title;
    QString imageUrl;
    QString storeUrl;
    bool played = false;
    bool operator==(const Game &) const = default;
};

/// One cover on the board: a game, or a group of games. A group goes by its main game's id and
/// cover, has its own title, and counts as played if any of its games does.
struct Item : Game {
    QList<Game> group; ///< Every game in the group, main game first. Empty if it isn't one.

    bool isGroup() const { return !group.isEmpty(); }
    QList<Game> games() const { return isGroup() ? group : QList<Game>{*this}; }
};

/// An ordered list.
struct GameList {
    QString name;
    QList<Item> items;
};

/// The whole board is a list of lists, all ordered: one per tier, best first, then the tray that
/// holds every game that isn't ranked yet.
using Board = QList<GameList>;

namespace Lists {
inline const QStringList Tiers{QStringLiteral("S"), QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C"), QStringLiteral("D")};
inline const QString Tray = QStringLiteral("tray");
inline const QStringList All = Tiers + QStringList{Tray};
} // namespace Lists
