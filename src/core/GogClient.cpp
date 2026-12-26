#include "core/GogClient.h"

#include "core/Http.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QUrlQuery>

namespace {

const QString AuthBase = QStringLiteral("https://auth.gog.com");
const QString EmbedBase = QStringLiteral("https://embed.gog.com");
const QString SmallImage = QStringLiteral("_196.jpg");
constexpr int MaxPages = 500;

QUrl withQuery(const QString &base, const QList<QPair<QString, QString>> &params)
{
    QUrl url(base);
    QUrlQuery q;
    for (const auto &[k, v] : params)
        q.addQueryItem(k, QString::fromLatin1(QUrl::toPercentEncoding(v)));
    url.setQuery(q.toString(QUrl::FullyEncoded), QUrl::StrictMode);
    return url;
}

QNetworkRequest authorized(const QUrl &url, const QString &accessToken)
{
    auto r = Http::request(url);
    r.setRawHeader("Authorization", "Bearer " + accessToken.toUtf8());
    return r;
}

} // namespace

GogClient::GogClient(QNetworkAccessManager *nam, AccountStore *accounts)
    : m_nam(nam)
    , m_accounts(accounts)
{
}

bool GogClient::isConnected() const
{
    auto a = m_accounts->account(store());
    return a && !a->refreshToken.isEmpty();
}

QUrl GogClient::loginUrl()
{
    return withQuery(AuthBase + QStringLiteral("/auth"), {
        {QStringLiteral("client_id"), ClientId},
        {QStringLiteral("redirect_uri"), RedirectUri},
        {QStringLiteral("response_type"), QStringLiteral("code")},
        {QStringLiteral("layout"), QStringLiteral("client2")},
    });
}

bool GogClient::isLoginSuccessUrl(const QUrl &url)
{
    return url.scheme() == u"https" && url.host() == u"embed.gog.com" && url.path() == u"/on_login_success";
}

std::optional<QString> GogClient::codeFromUrl(const QUrl &url)
{
    const QString code = QUrlQuery(url).queryItemValue(QStringLiteral("code"), QUrl::FullyDecoded);
    if (code.isEmpty())
        return std::nullopt;
    return code;
}

QString GogClient::normalizeImageUrl(const QString &image)
{
    if (image.trimmed().isEmpty())
        return {};
    const QString url = image.startsWith(u"//") ? QStringLiteral("https:") + image : image;
    // GOG returns an image base without size suffix, e.g. //images-1.gog-statics.com/abc
    return QFileInfo(QUrl(url).path()).suffix().isEmpty() ? url + SmallImage : url;
}

QString GogClient::largeImageUrl(const QString &imageUrl)
{
    return imageUrl.endsWith(SmallImage) ? imageUrl.chopped(SmallImage.size()) + QStringLiteral("_1600.jpg") : imageUrl;
}

QString GogClient::normalizeStoreUrl(const QString &url)
{
    if (url.trimmed().isEmpty())
        return {};
    if (url.startsWith(u"http", Qt::CaseInsensitive))
        return url;
    return QStringLiteral("https://www.gog.com") + (url.startsWith(u'/') ? url : u'/' + url);
}

void GogClient::apply(StoreAccount &account, const Token &token)
{
    account.accessToken = token.accessToken;
    if (!token.refreshToken.isEmpty())
        account.refreshToken = token.refreshToken;
    account.accessTokenExpiresUtc = QDateTime::currentDateTimeUtc().addSecs(token.expiresIn);
}

void GogClient::requestToken(QList<QPair<QString, QString>> params, const QString &failureMessage,
                             std::function<void(std::expected<Token, QString>)> done)
{
    params.append({QStringLiteral("client_id"), ClientId});
    params.append({QStringLiteral("client_secret"), ClientSecret});
    Http::getJson(m_nam, Http::request(withQuery(AuthBase + QStringLiteral("/token"), params)),
                  [failureMessage, done = std::move(done)](auto result) {
        if (!result) {
            done(std::unexpected(result.error().status == 0
                                     ? QStringLiteral("Couldn't reach GOG: %1").arg(result.error().message)
                                     : failureMessage));
            return;
        }
        const auto o = result->object();
        Token token;
        token.accessToken = o.value(u"access_token").toString();
        token.refreshToken = o.value(u"refresh_token").toString();
        token.expiresIn = o.value(u"expires_in").toInt(3600);
        if (token.accessToken.isEmpty())
            done(std::unexpected(failureMessage));
        else
            done(token);
    });
}

void GogClient::completeLogin(const QString &code, std::function<void(std::expected<StoreAccount, QString>)> done)
{
    requestToken({{QStringLiteral("grant_type"), QStringLiteral("authorization_code")},
                  {QStringLiteral("code"), code},
                  {QStringLiteral("redirect_uri"), RedirectUri}},
                 QStringLiteral("GOG didn't accept the login. Please try logging in again."),
                 [this, done = std::move(done)](std::expected<Token, QString> token) {
        if (!token) {
            done(std::unexpected(token.error()));
            return;
        }
        StoreAccount account;
        account.store = store();
        account.connectedUtc = QDateTime::currentDateTimeUtc();
        apply(account, *token);
        fetchUsername(account.accessToken, [this, account, done](QString name) mutable {
            account.displayName = name;
            if (!m_accounts->saveAccount(account))
                done(std::unexpected(QStringLiteral("Couldn't save the GOG account.")));
            else
                done(account);
        });
    });
}

void GogClient::withAccessToken(std::function<void(std::expected<QString, QString>)> done)
{
    auto account = m_accounts->account(store());
    if (!account || account->refreshToken.isEmpty()) {
        done(std::unexpected(QStringLiteral("GOG isn't connected yet.")));
        return;
    }
    if (!account->accessToken.isEmpty()
        && account->accessTokenExpiresUtc > QDateTime::currentDateTimeUtc().addSecs(120)) {
        done(account->accessToken);
        return;
    }
    requestToken({{QStringLiteral("grant_type"), QStringLiteral("refresh_token")},
                  {QStringLiteral("refresh_token"), account->refreshToken}},
                 QStringLiteral("GOG login has expired. In Settings, disconnect GOG and connect it again."),
                 [this, account = *account, done = std::move(done)](std::expected<Token, QString> token) mutable {
        if (!token) {
            done(std::unexpected(token.error()));
            return;
        }
        apply(account, *token);
        m_accounts->saveAccount(account);
        done(account.accessToken);
    });
}

void GogClient::fetchUsername(const QString &accessToken, std::function<void(QString)> done)
{
    Http::getJson(m_nam, authorized(QUrl(EmbedBase + QStringLiteral("/userData.json")), accessToken),
                  [done = std::move(done)](auto result) {
        done(result ? result->object().value(u"username").toString() : QString());
    });
}

void GogClient::fetchOwnedGames(std::function<void(GamesResult)> done)
{
    withAccessToken([this, done = std::move(done)](std::expected<QString, QString> token) {
        if (!token) {
            done(std::unexpected(token.error()));
            return;
        }
        fetchPage(*token, 1, std::make_shared<QList<StoreGame>>(), done);
    });
}

void GogClient::fetchPage(const QString &accessToken, int page, std::shared_ptr<QList<StoreGame>> games,
                          std::function<void(GamesResult)> done)
{
    const auto url = withQuery(EmbedBase + QStringLiteral("/account/getFilteredProducts"), {
        {QStringLiteral("mediaType"), QStringLiteral("1")},
        {QStringLiteral("sortBy"), QStringLiteral("title")},
        {QStringLiteral("page"), QString::number(page)},
    });
    Http::getJson(m_nam, authorized(url, accessToken),
                  [this, accessToken, page, games, done = std::move(done)](auto result) {
        if (!result) {
            const auto &e = result.error();
            done(std::unexpected(e.status == 401
                                     ? QStringLiteral("GOG login has expired. In Settings, disconnect GOG and connect it again.")
                                     : QStringLiteral("GOG returned %1 while listing games.").arg(e.message)));
            return;
        }
        const auto root = result->object();
        for (const auto &v : root.value(u"products").toArray()) {
            const auto p = v.toObject();
            StoreGame game;
            game.store = store();
            game.storeId = p.value(u"id").toVariant().toString();
            game.title = p.value(u"title").toString();
            if (game.title.trimmed().isEmpty())
                game.title = QStringLiteral("GOG product %1").arg(game.storeId);
            game.imageUrl = normalizeImageUrl(p.value(u"image").toString());
            game.storeUrl = normalizeStoreUrl(p.value(u"url").toString());
            games->append(game);
        }
        const int totalPages = root.value(u"totalPages").toInt(1);
        if (page >= totalPages || page >= MaxPages)
            done(*games);
        else
            fetchPage(accessToken, page + 1, games, done);
    });
}
