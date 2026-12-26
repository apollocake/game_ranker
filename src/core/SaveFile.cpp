#include "core/SaveFile.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>

namespace SaveFile {

namespace {

constexpr int Version = 1;
constexpr qint64 MaxSize = 20 * 1024 * 1024; // far beyond any library; guards against picking a huge file
const QString Format = QStringLiteral("game-ranker-save");

bool isStrings(const QJsonValue &value)
{
    const auto array = value.toArray();
    return value.isArray() && std::all_of(array.begin(), array.end(), [](const QJsonValue &v) { return v.isString(); });
}

/// Lists of game ids and groups, and the Played ticks.
bool isSnapshot(const QJsonObject &o)
{
    if (!o.value(u"lists").isArray() || !o.value(u"played").isObject())
        return false;
    for (const auto &l : o.value(u"lists").toArray()) {
        const auto list = l.toObject();
        if (!list.value(u"name").isString() || !list.value(u"items").isArray())
            return false;
        for (const auto &item : list.value(u"items").toArray()) {
            const bool group = item.isObject() && item.toObject().value(u"title").isString() && isStrings(item.toObject().value(u"games"));
            if (!item.isString() && !group)
                return false;
        }
    }
    const auto played = o.value(u"played").toObject();
    return std::all_of(played.begin(), played.end(), [](const QJsonValue &v) { return v.isBool(); });
}

} // namespace

std::expected<void, QString> write(const QString &path, const QJsonObject &snapshot)
{
    QJsonObject o = snapshot;
    o.insert(QStringLiteral("format"), Format);
    o.insert(QStringLiteral("version"), Version);
    o.insert(QStringLiteral("savedUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    const QByteArray json = QJsonDocument(o).toJson();

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size() || !file.commit())
        return std::unexpected(file.errorString());
    return {};
}

std::expected<QJsonObject, QString> read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return std::unexpected(file.errorString());
    const auto notASave = std::unexpected(QStringLiteral("This isn't a Game Ranker save, or it's damaged."));
    if (file.size() > MaxSize)
        return notASave;
    const auto o = QJsonDocument::fromJson(file.readAll()).object();
    if (o.value(u"format").toString() != Format)
        return notASave;
    if (o.value(u"version").toInt() > Version)
        return std::unexpected(QStringLiteral("This save was made by a newer version of Game Ranker."));
    if (!isSnapshot(o))
        return notASave;
    return o;
}

} // namespace SaveFile
