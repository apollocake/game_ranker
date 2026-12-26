#include "core/GameDetails.h"

#include "core/Http.h"
#include "core/SteamStore.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMultiMap>
#include <QSqlError>
#include <QSqlQuery>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>

#include <memory>

namespace {

constexpr int MaxAgeDays = 30;
constexpr int MaxGenres = 3;

QString storeId(const Game &game)
{
    return game.id.section(u':', 1);
}

QUrl appDetailsUrl(const QString &appId)
{
    return QUrl(QStringLiteral("https://store.steampowered.com/api/appdetails?appids=%1&l=english&filters=release_date,screenshots").arg(appId));
}

/// The names in an array of objects like {"name": "..."}.
QStringList names(const QJsonValue &array)
{
    QStringList names;
    for (const auto &v : array.toArray())
        names.append(v.toObject().value(u"name").toString());
    names.removeAll(QString());
    return names;
}

QVariant toJson(const QStringList &list)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(list)).toJson(QJsonDocument::Compact));
}

QStringList fromJson(const QVariant &value)
{
    QStringList list;
    for (const auto &v : QJsonDocument::fromJson(value.toString().toUtf8()).array())
        list.append(v.toString());
    return list;
}

} // namespace

DetailsStore::DetailsStore(QNetworkAccessManager *nam, QSqlDatabase db)
    : m_nam(nam)
    , m_db(std::move(db))
{
}

// ---------- Database ----------

QHash<QString, GameDetails> DetailsStore::all() const
{
    QHash<QString, GameDetails> all;
    QSqlQuery q(m_db);
    q.exec(QStringLiteral("SELECT game, year, developer, genres, positive, review_count, screenshots FROM details"));
    while (q.next()) {
        GameDetails d;
        d.year = q.value(1).toInt();
        d.developer = q.value(2).toString();
        d.genres = fromJson(q.value(3));
        if (q.value(5).toInt() > 0)
            d.reviews = ReviewScore{q.value(4).toDouble(), q.value(5).toInt()};
        d.screenshots = fromJson(q.value(6));
        all.insert(q.value(0).toString(), d);
    }
    return all;
}

QList<Game> DetailsStore::outdated(const QList<Game> &games) const
{
    QSet<QString> fresh;
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT game FROM details WHERE fetched >= ?"));
    q.addBindValue(QDateTime::currentSecsSinceEpoch() - MaxAgeDays * 24 * 60 * 60);
    q.exec();
    while (q.next())
        fresh.insert(q.value(0).toString());
    QList<Game> outdated = games;
    outdated.removeIf([&](const Game &game) { return fresh.contains(game.id); });
    return outdated;
}

std::expected<void, QString> DetailsStore::save(const QHash<QString, GameDetails> &details)
{
    if (!m_db.transaction())
        return std::unexpected(m_db.lastError().text());
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT OR REPLACE INTO details (game, fetched, year, developer, genres, positive, review_count, screenshots) "
                             "VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
    for (const auto &[id, d] : details.asKeyValueRange()) {
        const auto reviews = d.reviews.value_or(ReviewScore{});
        const QVariantList values{id, QDateTime::currentSecsSinceEpoch(), d.year, d.developer.isNull() ? QStringLiteral("") : d.developer, toJson(d.genres), reviews.positive, reviews.count,
                                  toJson(d.screenshots)};
        for (int i = 0; i < values.size(); ++i)
            q.bindValue(i, values[i]);
        if (!q.exec()) {
            const QString error = q.lastError().text();
            m_db.rollback();
            return std::unexpected(error);
        }
    }
    if (!m_db.commit())
        return std::unexpected(m_db.lastError().text());
    return {};
}

std::expected<void, QString> DetailsStore::saveReviews(const ReviewScores &scores)
{
    if (!m_db.transaction())
        return std::unexpected(m_db.lastError().text());
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("UPDATE details SET positive = ?, review_count = ? WHERE game = ?"));
    for (const auto &[id, score] : scores.asKeyValueRange()) {
        q.bindValue(0, score.positive);
        q.bindValue(1, score.count);
        q.bindValue(2, id);
        if (!q.exec()) {
            const QString error = q.lastError().text();
            m_db.rollback();
            return std::unexpected(error);
        }
    }
    if (!m_db.commit())
        return std::unexpected(m_db.lastError().text());
    return {};
}

// ---------- Stores ----------

GameDetails DetailsStore::parseSteam(const QJsonObject &storeItem, const QHash<int, QString> &tagNames)
{
    GameDetails d;
    const auto info = storeItem.value(u"basic_info").toObject();
    const auto release = storeItem.value(u"release").toObject();
    const qint64 released = release.value(u"original_release_date").toInteger(release.value(u"steam_release_date").toInteger());
    if (released > 0)
        d.year = QDateTime::fromSecsSinceEpoch(released, QTimeZone::UTC).date().year();
    d.developer = names(info.value(u"developers")).join(QStringLiteral(", "));
    for (const auto &tag : storeItem.value(u"tags").toArray()) { // the most fitting first
        const QString name = tagNames.value(tag.toObject().value(u"tagid").toInt());
        if (!name.isEmpty() && d.genres.size() < MaxGenres)
            d.genres.append(name);
    }
    const auto scores = Reviews::parseSteam({storeItem});
    if (!scores.isEmpty())
        d.reviews = *scores.constBegin();
    // Steam keeps the ones it marks as mature apart, which for some games is all of them. The store
    // page shows both, in this order.
    QMultiMap<int, QString> files;
    const auto screenshots = storeItem.value(u"screenshots").toObject();
    for (const auto &list : {screenshots.value(u"all_ages_screenshots"), screenshots.value(u"mature_content_screenshots")}) {
        for (const auto &v : list.toArray())
            files.insert(v.toObject().value(u"ordinal").toInt(), v.toObject().value(u"filename").toString());
    }
    for (auto file : std::as_const(files)) {
        const auto dot = file.lastIndexOf(QStringLiteral(".jpg"));
        if (dot >= 0)
            d.screenshots.append(QStringLiteral("https://shared.fastly.steamstatic.com/store_item_assets/") + file.insert(dot, QStringLiteral(".600x338")));
    }
    return d;
}

void DetailsStore::addSteamAppDetails(GameDetails &details, const QJsonObject &appDetails)
{
    static const QRegularExpression year(QStringLiteral("\\b(19|20)\\d\\d\\b"));
    const auto release = appDetails.value(u"release_date").toObject(); // {"date": "Oct 2, 2015"}
    if (details.year == 0)
        details.year = year.match(release.value(u"date").toString()).captured().toInt();
    if (!details.screenshots.isEmpty())
        return;
    for (const auto &v : appDetails.value(u"screenshots").toArray())
        details.screenshots.append(v.toObject().value(u"path_thumbnail").toString());
    details.screenshots.removeAll(QString());
}

GameDetails DetailsStore::parseGog(const QJsonObject &response)
{
    GameDetails d;
    const auto embedded = response.value(u"_embedded").toObject();
    const auto product = embedded.value(u"product").toObject();
    QString released = product.value(u"globalReleaseDate").toString();
    if (released.isEmpty())
        released = product.value(u"gogReleaseDate").toString();
    d.year = released.left(4).toInt();
    d.developer = names(embedded.value(u"developers")).join(QStringLiteral(", "));
    d.genres = names(embedded.value(u"tags")).mid(0, MaxGenres);
    for (const auto &v : embedded.value(u"screenshots").toArray()) {
        QString url = v.toObject().value(u"_links").toObject().value(u"self").toObject().value(u"href").toString();
        if (!url.isEmpty())
            d.screenshots.append(url.replace(QStringLiteral("{formatter}"), QStringLiteral("product_card_screenshot_748")));
    }
    return d;
}

void DetailsStore::fetch(const QList<Game> &games, Done done)
{
    struct State {
        QHash<QString, GameDetails> details;
        ReviewScores gogReviews;
        bool gogReviewsFailed = false;
        QString error;
        int waiting = 1; // held until every request is sent
    };
    auto state = std::make_shared<State>();
    const auto finishOne = [this, state, done = std::move(done)](const QString &error) {
        if (state->error.isEmpty())
            state->error = error;
        if (--state->waiting > 0)
            return;
        for (auto it = state->details.begin(); it != state->details.end();) {
            const bool gog = it.key().startsWith(u"gog:");
            if (gog && state->gogReviews.contains(it.key()))
                it->reviews = state->gogReviews.value(it.key());
            // Saving it without reviews would keep them missing until it's outdated.
            it = gog && state->gogReviewsFailed ? state->details.erase(it) : std::next(it);
        }
        if (auto saved = save(state->details); !saved && state->error.isEmpty())
            state->error = saved.error();
        done(state->error);
    };

    QStringList steam;
    QList<Game> gog;
    for (const auto &game : games) {
        if (game.store == u"steam") {
            steam.append(storeId(game));
        } else if (game.store == u"gog") {
            gog.append(game);
            ++state->waiting;
            const QUrl url(QStringLiteral("https://api.gog.com/v2/games/%1?locale=en-US").arg(storeId(game)));
            Http::getJson(m_nam, Http::request(url), [state, finishOne, id = game.id](std::expected<QJsonDocument, HttpError> result) {
                const bool unknownGame = !result && result.error().status == 404; // has no store page (any more)
                if (result || unknownGame)
                    state->details.insert(id, parseGog(result ? result->object() : QJsonObject()));
                finishOne(result || unknownGame ? QString() : QStringLiteral("Couldn't get game details from GOG: %1").arg(result.error().message));
            });
        }
    }
    if (!gog.isEmpty()) {
        ++state->waiting;
        Reviews::fetch(m_nam, gog, [state, finishOne](std::expected<ReviewScores, QString> scores) {
            state->gogReviewsFailed = !scores;
            if (scores)
                state->gogReviews = *scores;
            finishOne(scores ? QString() : scores.error());
        });
    }
    if (!steam.isEmpty()) {
        ++state->waiting;
        const QUrl tags(QStringLiteral("https://api.steampowered.com/IStoreService/GetTagList/v1/?language=english"));
        Http::getJson(m_nam, Http::request(tags), [this, state, finishOne, steam](std::expected<QJsonDocument, HttpError> result) {
            if (!result) {
                finishOne(QStringLiteral("Couldn't get game details from Steam: %1").arg(result.error().message));
                return;
            }
            QHash<int, QString> tagNames;
            for (const auto &v : result->object().value(u"response").toObject().value(u"tags").toArray())
                tagNames.insert(v.toObject().value(u"tagid").toInt(), v.toObject().value(u"name").toString());
            const QJsonObject wanted{{QStringLiteral("include_basic_info"), true}, {QStringLiteral("include_release"), true},
                                     {QStringLiteral("include_reviews"), true}, {QStringLiteral("include_tag_count"), 5}, {QStringLiteral("include_screenshots"), true}};
            SteamStore::fetchItems(m_nam, steam, wanted, [this, state, finishOne, steam, tagNames](std::expected<QJsonArray, QString> items) {
                if (!items) {
                    finishOne(QStringLiteral("Couldn't get game details from Steam: %1").arg(items.error()));
                    return;
                }
                for (const auto &id : steam)
                    state->details.insert(QStringLiteral("steam:") + id, {}); // also the ones Steam says nothing about
                for (const auto &item : *items)
                    state->details.insert(QStringLiteral("steam:%1").arg(item.toObject().value(u"appid").toInteger()), parseSteam(item.toObject(), tagNames));
                // A few games have no release date or screenshots there. Doing without is no reason to fail.
                for (const auto &id : steam) {
                    const auto known = state->details.value(QStringLiteral("steam:") + id);
                    if (known.year > 0 && !known.screenshots.isEmpty())
                        continue;
                    ++state->waiting;
                    Http::getJson(m_nam, Http::request(appDetailsUrl(id)), [state, finishOne, id](std::expected<QJsonDocument, HttpError> result) {
                        if (result)
                            addSteamAppDetails(state->details[QStringLiteral("steam:") + id], result->object().value(id).toObject().value(u"data").toObject());
                        finishOne({});
                    });
                }
                finishOne({});
            });
        });
    }
    finishOne({});
}
