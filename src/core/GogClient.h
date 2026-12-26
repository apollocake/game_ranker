#pragma once

#include "core/AccountStore.h"
#include "core/StoreClient.h"

#include <QUrl>

#include <memory>

class QNetworkAccessManager;

/// GOG via the (unofficial) GOG Galaxy OAuth flow — the same one Lutris, Heroic and
/// Minigalaxy use. The login window watches for GOG's landing page and grabs the code.
class GogClient : public StoreClient
{
public:
    /// Publicly known GOG Galaxy client credentials (GOG has no developer program).
    static inline const QString ClientId = QStringLiteral("46899977096215655");
    static inline const QString ClientSecret = QStringLiteral("9d85c43b1482497dbbce61f6e4aa173a433796eeae2ca8c5f6129f2dc4de46d9");
    static inline const QString RedirectUri = QStringLiteral("https://embed.gog.com/on_login_success?origin=client");

    GogClient(QNetworkAccessManager *nam, AccountStore *accounts);

    QString store() const override { return QStringLiteral("gog"); }
    QString label() const override { return QStringLiteral("GOG"); }
    bool isConnected() const override;
    void fetchOwnedGames(std::function<void(GamesResult)> done) override;

    static QUrl loginUrl();
    static bool isLoginSuccessUrl(const QUrl &url);
    static std::optional<QString> codeFromUrl(const QUrl &url);
    static QString normalizeImageUrl(const QString &image);
    /// The same picture as normalizeImageUrl() gives, but 1600 pixels wide. Other addresses stay as they are.
    static QString largeImageUrl(const QString &imageUrl);
    static QString normalizeStoreUrl(const QString &url);

    /// Exchanges the login code for tokens and saves the account.
    void completeLogin(const QString &code, std::function<void(std::expected<StoreAccount, QString>)> done);

private:
    struct Token {
        QString accessToken;
        QString refreshToken;
        int expiresIn = 3600;
    };

    void requestToken(QList<QPair<QString, QString>> params, const QString &failureMessage,
                      std::function<void(std::expected<Token, QString>)> done);
    void withAccessToken(std::function<void(std::expected<QString, QString>)> done);
    void fetchPage(const QString &accessToken, int page, std::shared_ptr<QList<StoreGame>> games,
                   std::function<void(GamesResult)> done);
    void fetchUsername(const QString &accessToken, std::function<void(QString)> done);
    static void apply(StoreAccount &account, const Token &token);

    QNetworkAccessManager *m_nam;
    AccountStore *m_accounts;
};
