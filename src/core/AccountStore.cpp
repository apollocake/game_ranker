#include "core/AccountStore.h"

#include <QJsonDocument>
#include <QSqlQuery>

namespace {

void putString(QJsonObject &o, const char *key, const QString &value)
{
    if (value.isEmpty())
        o.remove(QLatin1String(key));
    else
        o.insert(QLatin1String(key), value);
}

void putTime(QJsonObject &o, const char *key, const QDateTime &value)
{
    if (value.isValid())
        o.insert(QLatin1String(key), value.toUTC().toString(Qt::ISODateWithMs));
    else
        o.remove(QLatin1String(key));
}

QDateTime getTime(const QJsonObject &o, const char *key)
{
    return QDateTime::fromString(o.value(QLatin1String(key)).toString(), Qt::ISODateWithMs);
}

} // namespace

QJsonObject StoreAccount::toJson() const
{
    QJsonObject o = extra;
    o.insert(QStringLiteral("store"), store);
    putString(o, "displayName", displayName);
    putTime(o, "connectedUtc", connectedUtc);
    putString(o, "steamId", steamId);
    putString(o, "accessToken", accessToken);
    putString(o, "refreshToken", refreshToken);
    putTime(o, "accessTokenExpiresUtc", accessTokenExpiresUtc);
    return o;
}

StoreAccount StoreAccount::fromJson(const QJsonObject &o)
{
    StoreAccount a;
    a.extra = o;
    a.store = o.value(QStringLiteral("store")).toString();
    a.displayName = o.value(QStringLiteral("displayName")).toString();
    a.connectedUtc = getTime(o, "connectedUtc");
    a.steamId = o.value(QStringLiteral("steamId")).toString();
    a.accessToken = o.value(QStringLiteral("accessToken")).toString();
    a.refreshToken = o.value(QStringLiteral("refreshToken")).toString();
    a.accessTokenExpiresUtc = getTime(o, "accessTokenExpiresUtc");
    return a;
}

AccountStore::AccountStore(QSqlDatabase db)
    : m_db(std::move(db))
{
}

std::optional<StoreAccount> AccountStore::account(const QString &store) const
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("SELECT doc FROM accounts WHERE store = ?"));
    q.addBindValue(store);
    if (q.exec() && q.next())
        return StoreAccount::fromJson(QJsonDocument::fromJson(q.value(0).toString().toUtf8()).object());
    return std::nullopt;
}

bool AccountStore::saveAccount(const StoreAccount &account)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("INSERT INTO accounts (store, doc) VALUES (?, ?) "
                             "ON CONFLICT (store) DO UPDATE SET doc = excluded.doc"));
    q.addBindValue(account.store);
    q.addBindValue(QString::fromUtf8(QJsonDocument(account.toJson()).toJson(QJsonDocument::Compact)));
    return q.exec();
}

bool AccountStore::removeAccount(const QString &store)
{
    QSqlQuery q(m_db);
    q.prepare(QStringLiteral("DELETE FROM accounts WHERE store = ?"));
    q.addBindValue(store);
    return q.exec() && q.numRowsAffected() > 0;
}
