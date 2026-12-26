#pragma once

#include <QByteArray>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QString>
#include <QUrl>

#include <expected>
#include <functional>

class QNetworkAccessManager;

struct HttpError {
    int status = 0;  ///< HTTP status, or 0 for a network failure.
    QString message;
};

using JsonCallback = std::function<void(std::expected<QJsonDocument, HttpError>)>;

namespace Http {

QNetworkRequest request(const QUrl &url);

void getJson(QNetworkAccessManager *nam, const QNetworkRequest &request, JsonCallback done);

} // namespace Http
