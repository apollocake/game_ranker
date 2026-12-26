#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <expected>
#include <functional>

class QNetworkAccessManager;

/// Steam's public store data. Needs no sign-in.
namespace SteamStore {

/// Asks for the store items of `appIds`. `include` names the data wanted, e.g. {"include_assets": true}.
/// Fails as a whole if any part of it fails.
void fetchItems(QNetworkAccessManager *nam, const QStringList &appIds, const QJsonObject &include,
                std::function<void(std::expected<QJsonArray, QString>)> done);

QUrl itemsUrl(const QStringList &appIds, const QJsonObject &include);

/// The address of an item's wide cover, or empty if it has none. Newer artwork sits in a folder
/// with a random name, so it can't be guessed from the app id.
QString coverUrl(const QJsonObject &item);

} // namespace SteamStore
