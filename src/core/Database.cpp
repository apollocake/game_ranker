#include "core/Database.h"

#include "core/Board.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

namespace Database {

namespace {

constexpr int SchemaVersion = 6;
const QString Memory = QStringLiteral(":memory:");

QString dataFile(const QString &name)
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(name);
}

/// Runs `select` on an old database, read-only, and `insert` on `db` for every row it returns, with
/// the row's `columns` values. Does nothing if there is no old database.
std::expected<void, QString> copyFrom(const QString &from, const QString &select, QSqlDatabase &db, const QString &insert, int columns)
{
    if (from.isEmpty() || !QFileInfo::exists(from))
        return {};
    const QString connection = db.connectionName() + QStringLiteral("-import");
    QString error;
    {
        auto old = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        old.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        old.setDatabaseName(from);
        if (!old.open()) {
            error = old.lastError().text();
        } else {
            QSqlQuery read(old), write(db);
            write.prepare(insert);
            if (!read.exec(select))
                error = read.lastError().text();
            while (error.isEmpty() && read.next()) {
                for (int c = 0; c < columns; ++c)
                    write.bindValue(c, read.value(c));
                if (!write.exec())
                    error = write.lastError().text();
            }
        }
    }
    QSqlDatabase::removeDatabase(connection);
    if (!error.isEmpty())
        return std::unexpected(QStringLiteral("Couldn't copy your games from %1: %2").arg(from, error));
    return {};
}

std::expected<void, QString> run(QSqlDatabase &db, const QStringList &statements)
{
    QSqlQuery q(db);
    for (const auto &statement : statements) {
        if (!q.exec(statement))
            return std::unexpected(QStringLiteral("%1\n(%2)").arg(q.lastError().text(), statement));
    }
    return {};
}

/// Version 1: the board. All imported games start in the tray; the old Play Next order only
/// decides the order they're in there.
std::expected<void, QString> createBoard(QSqlDatabase &db, const QString &importFrom)
{
    return run(db, {
        QStringLiteral("CREATE TABLE games ("
                       "  id         TEXT PRIMARY KEY,"
                       "  store      TEXT NOT NULL,"
                       "  title      TEXT NOT NULL,"
                       "  image_url  TEXT NOT NULL,"
                       "  store_url  TEXT NOT NULL,"
                       "  in_library INTEGER NOT NULL)"),
        QStringLiteral("CREATE TABLE entries ("
                       "  game     TEXT PRIMARY KEY REFERENCES games (id),"
                       "  list     TEXT NOT NULL,"
                       "  position INTEGER NOT NULL)"),
        QStringLiteral("CREATE INDEX entries_list ON entries (list, position)"),
        QStringLiteral("CREATE TABLE accounts ("
                       "  store TEXT PRIMARY KEY,"
                       "  doc   TEXT NOT NULL CHECK (json_valid(doc)))"),
    }).and_then([&] {
        return copyFrom(importFrom,
                        QStringLiteral("SELECT id, doc->>'store', doc->>'title', coalesce(doc->>'imageUrl', ''), "
                                       "coalesce(doc->>'storeUrl', ''), NOT coalesce(doc->>'missingFromStore', 0) FROM games"),
                        db, QStringLiteral("INSERT INTO games (id, store, title, image_url, store_url, in_library) VALUES (?, ?, ?, ?, ?, ?)"), 6);
    }).and_then([&] {
        return copyFrom(importFrom,
                        QStringLiteral("SELECT id, '%1', row_number() OVER (ORDER BY doc->>'playNext' DESC NULLS LAST, "
                                       "doc->>'playNextOrder' NULLS LAST, doc->>'title' COLLATE NOCASE) FROM games").arg(Lists::Tray),
                        db, QStringLiteral("INSERT INTO entries (game, list, position) VALUES (?, ?, ?)"), 3);
    }).and_then([&] {
        return copyFrom(importFrom, QStringLiteral("SELECT store, doc FROM accounts"), db,
                        QStringLiteral("INSERT INTO accounts (store, doc) VALUES (?, ?)"), 2);
    });
}

/// Version 2: whether a game has been played. `store_played` is what the store says; `played` is
/// the user's own answer, or NULL to go by the store.
std::expected<void, QString> addPlayed(QSqlDatabase &db, const QString &importFrom)
{
    return run(db, {
        QStringLiteral("ALTER TABLE games ADD COLUMN store_played INTEGER NOT NULL DEFAULT 0"),
        QStringLiteral("ALTER TABLE games ADD COLUMN played INTEGER"),
    }).and_then([&] {
        return copyFrom(importFrom,
                        QStringLiteral("SELECT coalesce(doc->>'playtimeMinutes', 0) > 0, nullif(coalesce(doc->>'played', 0), 0), id FROM games"),
                        db, QStringLiteral("UPDATE games SET store_played = ?, played = ? WHERE id = ?"), 3);
    });
}

/// Version 3: groups of games that share one spot.
std::expected<void, QString> addGroups(QSqlDatabase &db)
{
    return run(db, {
        QStringLiteral("CREATE TABLE groups ("
                       "  main_game TEXT PRIMARY KEY REFERENCES games (id),"
                       "  title     TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE members ("
                       "  game      TEXT PRIMARY KEY REFERENCES games (id),"
                       "  main_game TEXT NOT NULL REFERENCES groups (main_game),"
                       "  position  INTEGER NOT NULL)"),
    });
}

/// Version 6: what the stores tell about games. It can always be fetched again, so earlier versions
/// of the table, with another layout or missing screenshots, are simply replaced.
std::expected<void, QString> addDetails(QSqlDatabase &db)
{
    return run(db, {
        QStringLiteral("DROP TABLE IF EXISTS details"),
        QStringLiteral("CREATE TABLE details ("
                       "  game         TEXT PRIMARY KEY REFERENCES games (id),"
                       "  fetched      INTEGER NOT NULL,"
                       "  year         INTEGER NOT NULL,"
                       "  developer    TEXT NOT NULL,"
                       "  genres       TEXT NOT NULL,"
                       "  positive     REAL NOT NULL,"
                       "  review_count INTEGER NOT NULL,"
                       "  screenshots  TEXT NOT NULL)"),
    });
}

} // namespace

QString defaultPath()
{
    return dataFile(QStringLiteral("tierboard.sqlite"));
}

QString oldPath()
{
    return dataFile(QStringLiteral("gameranker.sqlite"));
}

std::expected<QSqlDatabase, QString> open(const QString &path, const QString &importFrom, const QString &connectionName)
{
    if (path != Memory)
        QDir().mkpath(QFileInfo(path).absolutePath());

    auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    db.setDatabaseName(path);
    if (!db.open())
        return std::unexpected(db.lastError().text());

    // Holds store login tokens: owner read/write only.
    if (path != Memory)
        QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    QSqlQuery q(db);
    q.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    if (!q.exec(QStringLiteral("PRAGMA user_version")) || !q.next())
        return std::unexpected(q.lastError().text());
    const int version = q.value(0).toInt();
    q.finish();
    if (version >= SchemaVersion)
        return db;

    // In one go, so a failure leaves nothing half done.
    if (!db.transaction())
        return std::unexpected(db.lastError().text());
    std::expected<void, QString> done;
    if (version < 1)
        done = createBoard(db, importFrom);
    if (done && version < 2)
        done = addPlayed(db, importFrom);
    if (done && version < 3)
        done = addGroups(db);
    if (done && version < 6)
        done = addDetails(db);
    if (done)
        done = run(db, {QStringLiteral("PRAGMA user_version = %1").arg(SchemaVersion)});
    if (done && !db.commit())
        done = std::unexpected(db.lastError().text());
    if (!done) {
        db.rollback();
        return std::unexpected(done.error());
    }
    return db;
}

} // namespace Database
