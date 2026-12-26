#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QString>

#include <optional>

/// Connection details for one storefront ("steam", "gog").
struct StoreAccount {
    QString store;
    QString displayName;
    QDateTime connectedUtc;

    // Steam
    QString steamId;

    // GOG (OAuth)
    QString accessToken;
    QString refreshToken;
    QDateTime accessTokenExpiresUtc;

    QJsonObject extra; ///< Unknown fields, preserved on save.

    QJsonObject toJson() const;
    static StoreAccount fromJson(const QJsonObject &json);
};

/// Store accounts in the embedded database.
class AccountStore
{
public:
    explicit AccountStore(QSqlDatabase db);

    std::optional<StoreAccount> account(const QString &store) const;
    bool saveAccount(const StoreAccount &account);
    bool removeAccount(const QString &store);

private:
    QSqlDatabase m_db;
};
