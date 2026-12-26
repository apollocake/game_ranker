#include "core/SteamStore.h"

#include "core/Http.h"

#include <QJsonDocument>
#include <QUrlQuery>

namespace SteamStore {

namespace {
constexpr int BatchSize = 100;

void fetchFrom(QNetworkAccessManager *nam, const QStringList &appIds, qsizetype start, const QJsonObject &include, const QJsonArray &found,
               std::function<void(std::expected<QJsonArray, QString>)> done)
{
    if (start >= appIds.size()) {
        done(found);
        return;
    }
    Http::getJson(nam, Http::request(itemsUrl(appIds.mid(start, BatchSize), include)), [=](std::expected<QJsonDocument, HttpError> result) {
        if (!result) {
            done(std::unexpected(result.error().message));
            return;
        }
        const auto items = result->object().value(u"response").toObject().value(u"store_items").toArray();
        if (items.isEmpty()) {
            done(std::unexpected(QStringLiteral("it sent no games back.")));
            return;
        }
        QJsonArray all = found;
        for (const auto &item : items)
            all.append(item);
        fetchFrom(nam, appIds, start + BatchSize, include, all, done);
    });
}
} // namespace

void fetchItems(QNetworkAccessManager *nam, const QStringList &appIds, const QJsonObject &include,
                std::function<void(std::expected<QJsonArray, QString>)> done)
{
    fetchFrom(nam, appIds, 0, include, {}, std::move(done));
}

QUrl itemsUrl(const QStringList &appIds, const QJsonObject &include)
{
    QJsonArray ids;
    for (const auto &id : appIds)
        ids.append(QJsonObject{{QStringLiteral("appid"), id.toLongLong()}});
    const QJsonObject input{
        {QStringLiteral("ids"), ids},
        {QStringLiteral("context"), QJsonObject{{QStringLiteral("language"), QStringLiteral("english")}, {QStringLiteral("country_code"), QStringLiteral("US")}}},
        {QStringLiteral("data_request"), include},
    };
    QUrl url(QStringLiteral("https://api.steampowered.com/IStoreBrowseService/GetItems/v1/"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("input_json"),
                   QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Compact)))));
    url.setQuery(q.toString(QUrl::FullyEncoded), QUrl::StrictMode);
    return url;
}

QString coverUrl(const QJsonObject &item)
{
    const auto assets = item.value(u"assets").toObject();
    QString path = assets.value(u"asset_url_format").toString();
    const QString file = assets.value(u"header").toString();
    if (file.isEmpty() || !path.contains(u"${FILENAME}"))
        return {};
    path.replace(QStringLiteral("${FILENAME}"), file);
    return QStringLiteral("https://shared.fastly.steamstatic.com/store_item_assets/") + path;
}

} // namespace SteamStore
