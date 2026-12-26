#include "core/BoardStore.h"

#include <QJsonArray>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>

namespace {

const QString GameColumns = QStringLiteral("id, store, title, image_url, store_url, coalesce(played, store_played)");

Game readGame(const QSqlQuery &q)
{
    return {q.value(0).toString(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(), q.value(4).toString(), q.value(5).toBool()};
}

/// Runs statements inside a transaction; the first failure rolls everything back.
class Transaction
{
public:
    explicit Transaction(QSqlDatabase &db)
        : m_db(db)
        , m_ok(db.transaction())
    {
        if (!m_ok)
            m_error = db.lastError().text();
    }

    /// Runs `sql` and returns how many rows it changed.
    int run(const QString &sql, const QVariantList &values)
    {
        if (!m_ok)
            return 0;
        QSqlQuery q(m_db);
        q.prepare(sql);
        for (const auto &v : values)
            q.addBindValue(v);
        if (!q.exec()) {
            m_ok = false;
            m_error = q.lastError().text();
            return 0;
        }
        return q.numRowsAffected();
    }

    std::expected<void, QString> finish()
    {
        if (m_ok && m_db.commit())
            return {};
        if (m_ok)
            m_error = m_db.lastError().text();
        m_db.rollback();
        return std::unexpected(m_error);
    }

private:
    QSqlDatabase &m_db;
    bool m_ok;
    QString m_error;
};

const QString AppendEntry = QStringLiteral("INSERT INTO entries (game, list, position) "
                                           "SELECT ?, ?, coalesce(max(position), 0) + 1 FROM entries WHERE list = ?");

/// Makes `ids` the start of `list`, in that order.
void writeList(Transaction &t, const QString &list, const QStringList &ids)
{
    for (qsizetype i = 0; i < ids.size(); ++i)
        t.run(QStringLiteral("INSERT OR REPLACE INTO entries (game, list, position) VALUES (?, ?, ?)"), {ids[i], list, i + 1});
}

/// Remembers a group, main game first. Only the main game has an entry.
void writeGroup(Transaction &t, const QStringList &games, const QString &title)
{
    t.run(QStringLiteral("INSERT INTO groups (main_game, title) VALUES (?, ?)"), {games.first(), title});
    for (qsizetype i = 1; i < games.size(); ++i)
        t.run(QStringLiteral("INSERT INTO members (game, main_game, position) VALUES (?, ?, ?)"), {games[i], games.first(), i});
}

/// Forgets a group. Its other games need entries of their own afterwards.
void dissolve(Transaction &t, const QString &mainGame)
{
    t.run(QStringLiteral("DELETE FROM members WHERE main_game = ?"), {mainGame});
    t.run(QStringLiteral("DELETE FROM groups WHERE main_game = ?"), {mainGame});
}

} // namespace

BoardStore::BoardStore(QSqlDatabase db)
    : m_db(std::move(db))
{
}

Board BoardStore::board() const
{
    QHash<QString, QString> titles;
    QHash<QString, QList<Game>> others;
    QHash<QString, bool> inLibrary; // groups with another game that's still in its store
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT main_game, title FROM groups"));
    while (q.next())
        titles.insert(q.value(0).toString(), q.value(1).toString());
    q.exec(QStringLiteral("SELECT %1, main_game, in_library FROM members JOIN games ON games.id = members.game ORDER BY members.position").arg(GameColumns));
    while (q.next()) {
        others[q.value(6).toString()].append(readGame(q));
        if (q.value(7).toBool())
            inLibrary.insert(q.value(6).toString(), true);
    }

    Board board;
    for (const auto &name : Lists::All) {
        GameList list{name, {}};
        q.prepare(QStringLiteral("SELECT %1, in_library FROM entries JOIN games ON games.id = entries.game "
                                 "WHERE list = ? ORDER BY position").arg(GameColumns));
        q.addBindValue(name);
        q.exec();
        while (q.next()) {
            Item item{readGame(q), {}};
            if (!q.value(6).toBool() && !inLibrary.contains(item.id))
                continue;
            if (titles.contains(item.id)) {
                item.group = QList<Game>{item} + others.value(item.id);
                item.title = titles.value(item.id);
                item.played = std::any_of(item.group.begin(), item.group.end(), [](const Game &game) { return game.played; });
            }
            list.items.append(item);
        }
        board.append(list);
    }
    return board;
}

std::optional<Item> BoardStore::item(const QString &id) const
{
    for (const auto &list : board()) {
        for (const auto &item : list.items) {
            if (item.id == id)
                return item;
        }
    }
    return std::nullopt;
}

std::optional<Game> BoardStore::game(const QString &id) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT %1 FROM games WHERE id = ?").arg(GameColumns));
    q.addBindValue(id);
    if (q.exec() && q.next())
        return readGame(q);
    return std::nullopt;
}

QStringList BoardStore::entries(const QString &list) const
{
    QStringList ids;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT game FROM entries WHERE list = ? ORDER BY position"));
    q.addBindValue(list);
    q.exec();
    while (q.next())
        ids.append(q.value(0).toString());
    return ids;
}

QHash<QString, QStringList> BoardStore::members() const
{
    QHash<QString, QStringList> groups;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT main_game, game FROM members ORDER BY position"));
    while (q.next())
        groups[q.value(0).toString()].append(q.value(1).toString());
    return groups;
}

std::expected<void, QString> BoardStore::move(const QStringList &ids, const QString &list, const QString &beforeId)
{
    if (!Lists::All.contains(list))
        return std::unexpected(QStringLiteral("There's no list '%1'.").arg(list));

    QStringList moving;
    for (const auto &name : Lists::All) {
        for (const auto &id : entries(name)) {
            if (ids.contains(id))
                moving.append(id);
        }
    }
    if (moving.size() != QSet(ids.begin(), ids.end()).size())
        return std::unexpected(QStringLiteral("The board changed in the meantime. Please try again."));

    // The target list as it will be. If `beforeId` is moving too, its next neighbor that stays
    // marks the spot.
    QStringList order;
    qsizetype at = -1;
    bool reached = false;
    for (const auto &id : entries(list)) {
        reached = reached || id == beforeId;
        if (moving.contains(id))
            continue;
        if (reached && at < 0)
            at = order.size();
        order.append(id);
    }
    if (!beforeId.isEmpty() && !reached)
        return std::unexpected(QStringLiteral("The list changed in the meantime. Please try again."));
    if (at < 0)
        at = order.size();

    Transaction t(m_db);
    if (list == Lists::Tray) {
        const auto groups = members();
        QStringList separate;
        for (const auto &id : std::as_const(moving)) {
            separate += QStringList{id} + groups.value(id);
            dissolve(t, id);
        }
        moving = separate;
    }
    for (qsizetype i = 0; i < moving.size(); ++i)
        order.insert(at + i, moving[i]);
    writeList(t, list, order);
    return t.finish();
}

std::expected<void, QString> BoardStore::setGroup(const QString &at, const QStringList &games, const QString &title)
{
    if (games.size() == 1)
        return std::unexpected(QStringLiteral("A group needs at least two games."));

    const auto groups = members();
    const auto entryOf = [&](const QString &game) {
        for (const auto &[mainGame, others] : groups.asKeyValueRange()) {
            if (others.contains(game))
                return mainGame;
        }
        return game;
    };

    QString list;
    QStringList ranked;
    for (const auto &tier : Lists::Tiers) {
        const auto ids = entries(tier);
        ranked += ids;
        if (ids.contains(at))
            list = tier;
    }

    // Every cover this touches, and the games in them that won't be in the new group.
    QStringList used{at};
    for (const auto &game : games) {
        if (const QString entry = entryOf(game); !used.contains(entry))
            used.append(entry);
    }
    QStringList separate;
    for (const auto &entry : std::as_const(used)) {
        if (!ranked.contains(entry))
            return std::unexpected(QStringLiteral("Only ranked games can be grouped."));
        for (const auto &game : QStringList{entry} + groups.value(entry)) {
            if (!games.contains(game))
                separate.append(game);
        }
    }

    QStringList order;
    for (const auto &entry : entries(list)) {
        if (entry == at)
            order += games.mid(0, 1) + separate;
        else if (!used.contains(entry))
            order.append(entry);
    }

    Transaction t(m_db);
    for (const auto &entry : std::as_const(used)) {
        dissolve(t, entry);
        t.run(QStringLiteral("DELETE FROM entries WHERE game = ?"), {entry});
    }
    writeList(t, list, order);
    if (!games.isEmpty())
        writeGroup(t, games, title);
    return t.finish();
}

std::expected<void, QString> BoardStore::setPlayed(const QString &id, bool played)
{
    Transaction t(m_db);
    // Agreeing with the store needs no answer of its own, so later playtime still counts.
    t.run(QStringLiteral("UPDATE games SET played = nullif(?, store_played) WHERE id = ?"), {int(played), id});
    return t.finish();
}

std::expected<void, QString> BoardStore::setTiers(const QMap<QString, QStringList> &tiers)
{
    // Everything, in its current order. Includes hidden games, whose old tier is cleared as well.
    QStringList rest;
    const auto groups = members();
    for (const auto &list : Lists::All) {
        for (const auto &id : entries(list))
            rest += QStringList{id} + groups.value(id);
    }

    Transaction t(m_db);
    for (const auto *table : {"members", "groups", "entries"})
        t.run(QStringLiteral("DELETE FROM %1").arg(QLatin1String(table)), {});
    for (const auto &[list, ids] : tiers.asKeyValueRange()) {
        QStringList known;
        for (const auto &id : ids) {
            if (rest.removeOne(id))
                known.append(id);
        }
        writeList(t, list, known);
    }
    writeList(t, Lists::Tray, rest);
    return t.finish();
}

QJsonObject BoardStore::snapshot() const
{
    QHash<QString, QString> titles;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT main_game, title FROM groups"));
    while (q.next())
        titles.insert(q.value(0).toString(), q.value(1).toString());

    const auto groups = members();
    QJsonArray lists;
    for (const auto &name : Lists::All) {
        QJsonArray items;
        for (const auto &id : entries(name)) {
            if (titles.contains(id))
                items.append(QJsonObject{{QStringLiteral("title"), titles.value(id)},
                                         {QStringLiteral("games"), QJsonArray::fromStringList(QStringList{id} + groups.value(id))}});
            else
                items.append(id);
        }
        lists.append(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("items"), items}});
    }

    QJsonObject played;
    q.exec(QStringLiteral("SELECT id, played FROM games WHERE played IS NOT NULL"));
    while (q.next())
        played.insert(q.value(0).toString(), q.value(1).toBool());
    return {{QStringLiteral("lists"), lists}, {QStringLiteral("played"), played}};
}

std::expected<int, QString> BoardStore::restore(const QJsonObject &snapshot)
{
    // Every game in the library, in its current order. What the snapshot doesn't mention is left over.
    QStringList rest;
    const auto groups = members();
    for (const auto &list : Lists::All) {
        for (const auto &id : entries(list))
            rest += QStringList{id} + groups.value(id);
    }
    int skipped = 0;
    QStringList mentioned;
    const auto take = [&](const QStringList &ids) {
        QStringList known;
        for (const auto &id : ids) {
            if (rest.removeOne(id))
                known.append(id);
            else if (!mentioned.contains(id))
                ++skipped;
            mentioned.append(id);
        }
        return known;
    };

    struct Group {
        QString title;
        QStringList games;
    };
    QMap<QString, QStringList> lists;
    QList<Group> newGroups;
    for (const auto &l : snapshot.value(u"lists").toArray()) {
        const QString name = l.toObject().value(u"name").toString();
        if (!Lists::All.contains(name))
            continue; // its games are left over, so they end up in the tray
        for (const auto &item : l.toObject().value(u"items").toArray()) {
            QStringList ids;
            for (const auto &id : item.isString() ? QJsonArray{item} : item.toObject().value(u"games").toArray())
                ids.append(id.toString());
            const auto known = take(ids);
            if (known.size() > 1 && name != Lists::Tray) { // a group can lose games, but needs two
                newGroups.append({item.toObject().value(u"title").toString(), known});
                lists[name].append(known.first());
            } else {
                lists[name] += known;
            }
        }
    }
    lists[Lists::Tray] += rest;

    Transaction t(m_db);
    for (const auto *table : {"members", "groups", "entries"})
        t.run(QStringLiteral("DELETE FROM %1").arg(QLatin1String(table)), {});
    for (const auto &[name, ids] : lists.asKeyValueRange())
        writeList(t, name, ids);
    for (const auto &group : std::as_const(newGroups))
        writeGroup(t, group.games, group.title);
    const auto played = snapshot.value(u"played").toObject();
    for (const auto &id : std::as_const(mentioned)) {
        const auto answer = played.value(id);
        t.run(QStringLiteral("UPDATE games SET played = ? WHERE id = ?"), {answer.isBool() ? QVariant(int(answer.toBool())) : QVariant(), id});
    }
    if (auto done = t.finish(); !done)
        return std::unexpected(done.error());
    return skipped;
}

std::expected<UpsertResult, QString> BoardStore::upsertFromStore(const QString &store, const QList<StoreGame> &games)
{
    QSet<QString> missing; // known games this store doesn't return
    QSet<QString> known;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT id, in_library FROM games WHERE store = ?"));
    q.addBindValue(store);
    q.exec();
    while (q.next()) {
        known.insert(q.value(0).toString());
        if (q.value(1).toBool())
            missing.insert(q.value(0).toString());
    }

    QList<StoreGame> sorted = games;
    std::stable_sort(sorted.begin(), sorted.end(), [](const StoreGame &a, const StoreGame &b) {
        return a.title.localeAwareCompare(b.title) < 0;
    });

    UpsertResult result;
    Transaction t(m_db);
    for (const auto &g : std::as_const(sorted)) {
        const QString id = g.store + u':' + g.storeId;
        t.run(QStringLiteral("INSERT INTO games (id, store, title, image_url, store_url, store_played, in_library) VALUES (?, ?, ?, ?, ?, ?, 1) "
                             "ON CONFLICT (id) DO UPDATE SET title = excluded.title, image_url = excluded.image_url, "
                             "store_url = excluded.store_url, store_played = excluded.store_played, in_library = 1"),
              {id, g.store, g.title, g.imageUrl, g.storeUrl, g.played});
        missing.remove(id);
        if (known.contains(id)) {
            ++result.updated;
        } else {
            known.insert(id);
            ++result.added;
            t.run(AppendEntry, {id, Lists::Tray, Lists::Tray});
        }
    }
    // An empty result is far more likely a sign-in problem than an emptied library, so don't hide everything.
    if (!games.isEmpty()) {
        for (const auto &id : std::as_const(missing))
            result.markedMissing += t.run(QStringLiteral("UPDATE games SET in_library = 0 WHERE id = ?"), {id});
    }
    if (auto done = t.finish(); !done)
        return std::unexpected(done.error());
    return result;
}
