#pragma once

#include <QJsonObject>
#include <QString>

#include <expected>

/// A saved board on disk: readable JSON with the lists, the groups and the user's Played ticks
/// (see BoardStore::snapshot). Never holds logins or store settings.
namespace SaveFile {

inline const QString Suffix = QStringLiteral("gameranker");

/// Replaces `path` only once everything is written, so a failure leaves an older save intact.
std::expected<void, QString> write(const QString &path, const QJsonObject &snapshot);

/// Fails if the file can't be read or isn't a save this version understands.
std::expected<QJsonObject, QString> read(const QString &path);

} // namespace SaveFile
