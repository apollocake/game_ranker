#pragma once

#include <QSqlDatabase>
#include <QString>

#include <expected>

/// Embedded SQLite store:
///   games     what the board shows: title, cover, store link, and whether it's been played
///   entries   which list each game or group is in, and where (see Lists). A group's entry is its main game's.
///   groups    title of each group, by main game
///   members   the other games in each group; they have no entry of their own
///   accounts  store logins
namespace Database {

/// ~/.local/share/GameRanker/tierboard.sqlite on Linux.
QString defaultPath();

/// The database of the versions before the tier board. Only ever read.
QString oldPath();

/// Opens the database at `path` (":memory:" works for tests), creating or upgrading it if needed. A
/// new database starts with the games and store logins from `importFrom`, if that file exists.
std::expected<QSqlDatabase, QString> open(const QString &path, const QString &importFrom = {},
                                          const QString &connectionName = QStringLiteral("gameranker"));

} // namespace Database
