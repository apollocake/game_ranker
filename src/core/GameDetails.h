#pragma once

#include "core/Board.h"
#include "core/Reviews.h"

#include <QHash>
#include <QSqlDatabase>

#include <expected>
#include <functional>
#include <optional>

class QNetworkAccessManager;

/// What the stores tell about a game, for the detail view. Nothing here is the user's own.
struct GameDetails {
    int year = 0; ///< 0 if the store doesn't say.
    QString developer;
    QStringList genres;
    std::optional<ReviewScore> reviews;
    QStringList screenshots; ///< Addresses.
};

/// Keeps game details in the database and gets missing ones from the stores, without signing in.
/// Screenshots are only kept as addresses, never downloaded here.
class DetailsStore
{
public:
    /// `error` is empty if all went well.
    using Done = std::function<void(const QString &error)>;

    DetailsStore(QNetworkAccessManager *nam, QSqlDatabase db);

    QHash<QString, GameDetails> all() const;
    /// The ones that were never asked for, or a while ago.
    QList<Game> outdated(const QList<Game> &games) const;

    /// Asks the stores about `games`. What arrived is kept even if some of it failed.
    void fetch(const QList<Game> &games, Done done);

    std::expected<void, QString> save(const QHash<QString, GameDetails> &details);
    /// Review scores that were fetched for something else. Only for games with details.
    std::expected<void, QString> saveReviews(const ReviewScores &scores);

    static GameDetails parseSteam(const QJsonObject &storeItem, const QHash<int, QString> &tagNames);
    /// Fills in the year and screenshots from Steam's other, per-game source, if they're missing.
    static void addSteamAppDetails(GameDetails &details, const QJsonObject &appDetails);
    static GameDetails parseGog(const QJsonObject &response);

private:
    QNetworkAccessManager *m_nam;
    QSqlDatabase m_db;
};
