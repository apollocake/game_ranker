#pragma once

#include <QList>
#include <QString>

#include <expected>

/// A game as reported by a storefront.
struct StoreGame {
    QString store;
    QString storeId;
    QString title;
    QString imageUrl;
    QString storeUrl;
    bool played = false; ///< The store has tracked playtime. GOG never says.
};

using GamesResult = std::expected<QList<StoreGame>, QString>;
