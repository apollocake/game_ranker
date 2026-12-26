#pragma once

#include "core/Board.h"
#include "core/StoreGame.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QSqlDatabase>

#include <expected>
#include <optional>

struct UpsertResult {
    int added = 0;
    int updated = 0;
    int markedMissing = 0;
    bool operator==(const UpsertResult &) const = default;
};

/// The games and the lists they're in (see Board). Every game is in exactly one list, by itself or
/// as part of a group.
class BoardStore
{
public:
    explicit BoardStore(QSqlDatabase db);

    /// Every list in Lists::All, in that order. Games no longer in their store are left out, but
    /// keep their spot in case they come back.
    Board board() const;
    std::optional<Game> game(const QString &id) const;
    /// The cover with this id, if it's on the board.
    std::optional<Item> item(const QString &id) const;

    /// Moves games and groups to `list`, just before `beforeId`, or to the end if that's empty. They end up
    /// next to each other, in the order they have on the board now (S first, the tray last).
    /// The tray holds no groups, so moving one there breaks it up.
    std::expected<void, QString> move(const QStringList &ids, const QString &list, const QString &beforeId = {});
    std::expected<void, QString> move(const QString &id, const QString &list, const QString &beforeId = {})
    {
        return move(QStringList{id}, list, beforeId);
    }

    /// Makes one group of `games` (main game first), in place of the cover `at`. All of them must be
    /// ranked; groups they were in are used up. Games of those groups that aren't in the new one
    /// become separate again, right after it. With no `games`, this just breaks up the group `at`.
    std::expected<void, QString> setGroup(const QString &at, const QStringList &games, const QString &title);

    /// The user's word on whether a game was played. Wins over what the store says.
    std::expected<void, QString> setPlayed(const QString &id, bool played);

    /// Replaces every ranking: `tiers` says which games go in each tier, in order. All other games
    /// go to the tray, the ones that were ranked first. An empty map clears the board. Breaks up all groups.
    std::expected<void, QString> setTiers(const QMap<QString, QStringList> &tiers);

    /// The whole arrangement: every list in order, the groups, and the user's own Played answers.
    /// Includes games that are gone from their store. Holds no logins.
    QJsonObject snapshot() const;

    /// Goes back to a snapshot that SaveFile::read() has checked. The library stays as it is now:
    /// games the snapshot doesn't know go to the end of the tray, ones the library doesn't know are
    /// skipped. Returns how many were skipped.
    std::expected<int, QString> restore(const QJsonObject &snapshot);

    /// Takes over the store's current library. New games go to the end of the tray, by title;
    /// known ones keep their spot. Games it no longer has are hidden, never deleted.
    std::expected<UpsertResult, QString> upsertFromStore(const QString &store, const QList<StoreGame> &games);

private:
    /// A list's entries in order, including ones that are gone from their store.
    QStringList entries(const QString &list) const;
    /// Main game -> the group's other games, in order.
    QHash<QString, QStringList> members() const;

    QSqlDatabase m_db;
};
