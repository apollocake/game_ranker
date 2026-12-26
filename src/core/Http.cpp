#include "core/Http.h"

#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>

namespace Http {

namespace {

constexpr int TimeoutMs = 60'000;

void handle(QNetworkReply *reply, std::function<void(std::expected<QByteArray, HttpError>)> done)
{
    QObject::connect(reply, &QNetworkReply::finished, reply, [reply, done = std::move(done)] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 0 && reply->error() != QNetworkReply::NoError) {
            done(std::unexpected(HttpError{0, reply->errorString()}));
            return;
        }
        if (status >= 400) {
            done(std::unexpected(HttpError{status, QStringLiteral("HTTP %1").arg(status)}));
            return;
        }
        done(reply->readAll());
    });
}

} // namespace

QNetworkRequest request(const QUrl &url)
{
    QNetworkRequest r(url);
    r.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("GameRanker/0.1"));
    r.setTransferTimeout(TimeoutMs);
    return r;
}

void getJson(QNetworkAccessManager *nam, const QNetworkRequest &request, JsonCallback done)
{
    handle(nam->get(request), [done = std::move(done)](std::expected<QByteArray, HttpError> body) {
        if (!body) {
            done(std::unexpected(body.error()));
            return;
        }
        QJsonParseError err{};
        auto doc = QJsonDocument::fromJson(*body, &err);
        if (err.error != QJsonParseError::NoError)
            done(std::unexpected(HttpError{200, QStringLiteral("Unexpected response: %1").arg(err.errorString())}));
        else
            done(doc);
    });
}

} // namespace Http
