#include "core/SteamClient.h"

#include "core/SteamStore.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

namespace {

const QString SignedInPath = QStringLiteral("/account/");

QUrl withQuery(const QString &base, const QString &key, const QString &value)
{
    QUrl url(base);
    QUrlQuery q;
    q.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    url.setQuery(q.toString(QUrl::FullyEncoded), QUrl::StrictMode);
    return url;
}

} // namespace

SteamClient::SteamClient(QNetworkAccessManager *nam, AccountStore *accounts)
    : m_nam(nam)
    , m_accounts(accounts)
{
}

bool SteamClient::isConnected() const
{
    auto a = m_accounts->account(store());
    return a && !a->steamId.isEmpty();
}

// ---------- Sign-in ----------

QUrl SteamClient::loginUrl()
{
    return withQuery(QStringLiteral("https://store.steampowered.com/login/"), QStringLiteral("redir"), SignedInPath.mid(1));
}

bool SteamClient::isSignedInUrl(const QUrl &url)
{
    return url.scheme() == u"https" && url.host() == u"store.steampowered.com" && url.path().startsWith(SignedInPath);
}

void SteamClient::connectAccount(std::function<void(std::expected<StoreAccount, QString>)> done)
{
    m_libraryProvider([this, done = std::move(done)](std::expected<Library, QString> library) {
        if (!library) {
            done(std::unexpected(library.error()));
            return;
        }
        StoreAccount account;
        account.store = store();
        account.steamId = library->steamId;
        account.displayName = library->displayName;
        account.connectedUtc = QDateTime::currentDateTimeUtc();
        if (!m_accounts->saveAccount(account))
            done(std::unexpected(QStringLiteral("Couldn't save the Steam account.")));
        else
            done(account);
    });
}

// ---------- Library ----------

QUrl SteamClient::libraryUrl()
{
    return withQuery(QStringLiteral("https://login.steampowered.com/jwt/refresh"), QStringLiteral("redir"),
                     QStringLiteral("https://steamcommunity.com/my/games/?tab=all"));
}

std::expected<SteamClient::Library, QString> SteamClient::parseLibrary(const QByteArray &json)
{
    static const QRegularExpression steamId64(QStringLiteral("^7656\\d{13}$"));
    const auto root = QJsonDocument::fromJson(json).object();

    Library library;
    library.steamId = root.value(u"steamid").toString();
    library.displayName = root.value(u"persona_name").toString();
    if (!steamId64.match(library.steamId).hasMatch() || !root.value(u"games").isArray())
        return std::unexpected(PageChanged);

    const auto games = root.value(u"games").toArray();
    for (const auto &v : games) {
        const auto g = v.toObject();
        const auto id = g.value(u"appid").toInteger();
        if (id <= 0 || g.value(u"family_shared").toBool()) // borrowed from a family member, not owned
            continue;
        const QString appId = QString::number(id);
        StoreGame game;
        game.store = QStringLiteral("steam");
        game.storeId = appId;
        game.title = g.value(u"name").toString();
        if (game.title.trimmed().isEmpty())
            game.title = QStringLiteral("Steam app %1").arg(appId);
        // Right for most games. fetchOwnedGames() replaces it where Steam says otherwise.
        game.imageUrl = QStringLiteral("https://cdn.cloudflare.steamstatic.com/steam/apps/%1/header.jpg").arg(appId);
        game.storeUrl = QStringLiteral("https://store.steampowered.com/app/%1").arg(appId);
        game.played = g.value(u"playtime_forever").toInt() > 0;
        library.games.append(game);
    }
    // Entries we can't read a single app id from mean the format changed, not an empty library.
    if (library.games.isEmpty() && !games.isEmpty() && games.first().toObject().value(u"appid").toInteger() <= 0)
        return std::unexpected(PageChanged);
    return library;
}

void SteamClient::useStoreCovers(QList<StoreGame> &games, const QJsonArray &storeItems)
{
    QHash<QString, QString> covers;
    for (const auto &v : storeItems) {
        const auto item = v.toObject();
        // A plain file name is at the usual address already, and probably cached.
        if (item.value(u"assets").toObject().value(u"header").toString().contains(u'/'))
            covers.insert(QString::number(item.value(u"appid").toInteger()), SteamStore::coverUrl(item));
    }
    for (auto &game : games) {
        if (const QString cover = covers.value(game.storeId); !cover.isEmpty())
            game.imageUrl = cover;
    }
}

void SteamClient::fetchOwnedGames(std::function<void(GamesResult)> done)
{
    auto account = m_accounts->account(store());
    if (!account || account->steamId.isEmpty()) {
        done(std::unexpected(QStringLiteral("Steam isn't connected yet.")));
        return;
    }
    m_libraryProvider([this, steamId = account->steamId, done = std::move(done)](std::expected<Library, QString> library) {
        if (!library) {
            done(std::unexpected(library.error()));
            return;
        }
        if (library->steamId != steamId) {
            done(std::unexpected(QStringLiteral("Steam is signed in to a different account. In Settings, disconnect Steam and connect it again.")));
            return;
        }
        QStringList appIds;
        for (const auto &game : std::as_const(library->games))
            appIds.append(game.storeId);
        SteamStore::fetchItems(m_nam, appIds, {{QStringLiteral("include_assets"), true}}, [games = library->games, done](std::expected<QJsonArray, QString> items) mutable {
            if (items) // without it, the sync is still worth having
                useStoreCovers(games, *items);
            done(games);
        });
    });
}
