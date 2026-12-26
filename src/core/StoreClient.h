#pragma once

#include "core/StoreGame.h"

#include <functional>

/// A storefront the library can be imported from. Add new stores by implementing this.
class StoreClient
{
public:
    virtual ~StoreClient() = default;

    virtual QString store() const = 0;  ///< "steam", "gog"
    virtual QString label() const = 0;  ///< "Steam", "GOG"
    virtual bool isConnected() const = 0;
    virtual void fetchOwnedGames(std::function<void(GamesResult)> done) = 0;
};
