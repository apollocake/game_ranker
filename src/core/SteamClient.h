#pragma once

#include "core/AccountStore.h"
#include "core/StoreClient.h"

#include <QJsonArray>
#include <QUrl>

class QNetworkAccessManager;

/// Steam without a Web API key: the user signs into Steam in an embedded browser, and the library
/// is read from their own Games page on steamcommunity.com (unofficial, like GOG's login).
/// Opening that page needs the browser session, so the UI supplies it through setLibraryProvider().
class SteamClient : public StoreClient
{
public:
    /// The signed-in user's Games page: who they are and what they own.
    struct Library {
        QString steamId;
        QString displayName;
        QList<StoreGame> games;
    };
    using LibraryCallback = std::function<void(std::expected<Library, QString>)>;
    using LibraryProvider = std::function<void(LibraryCallback)>;

    SteamClient(QNetworkAccessManager *nam, AccountStore *accounts);

    void setLibraryProvider(LibraryProvider provider) { m_libraryProvider = std::move(provider); }

    QString store() const override { return QStringLiteral("steam"); }
    QString label() const override { return QStringLiteral("Steam"); }
    bool isConnected() const override;
    void fetchOwnedGames(std::function<void(GamesResult)> done) override;

    /// Reads the Games page and saves the account it belongs to.
    void connectAccount(std::function<void(std::expected<StoreAccount, QString>)> done);

    static QUrl loginUrl();
    /// True once the login page has sent the browser on to the store (i.e. sign-in finished).
    static bool isSignedInUrl(const QUrl &url);

    /// The Games page, by way of Steam's session renewal (the site's login cookie lasts about a day).
    static QUrl libraryUrl();
    /// Parses {"steamid":"...","persona_name":"...","games":[...]} as extracted from the Games page.
    static std::expected<Library, QString> parseLibrary(const QByteArray &json);

    /// Switches games to the cover Steam's store lists, where that isn't at the usual address.
    static void useStoreCovers(QList<StoreGame> &games, const QJsonArray &storeItems);

    static inline const QString SessionExpired =
        QStringLiteral("Your Steam sign-in has expired. In Settings, disconnect Steam and connect it again.");
    static inline const QString PageChanged =
        QStringLiteral("You're signed in to Steam, but the app couldn't read your Games page. "
                       "Steam may have changed its website; signing in again won't help.");

private:
    QNetworkAccessManager *m_nam;
    AccountStore *m_accounts;
    LibraryProvider m_libraryProvider;
};
