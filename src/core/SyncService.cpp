#include "core/SyncService.h"

#include <memory>

QString SyncResult::summary() const
{
    if (!error.isEmpty())
        return QStringLiteral("%1: %2").arg(label, error);
    QString s = QStringLiteral("%1: %2 games (%3 new").arg(label).arg(fetched).arg(added);
    if (markedMissing > 0)
        s += QStringLiteral(", %1 no longer in library").arg(markedMissing);
    s += u')';
    if (!warning.isEmpty())
        s += QStringLiteral(". ") + warning;
    return s;
}

SyncService::SyncService(BoardStore *board, QList<StoreClient *> clients)
    : m_board(board)
    , m_clients(std::move(clients))
{
}

void SyncService::sync(StoreClient *client, std::function<void(SyncResult)> done)
{
    client->fetchOwnedGames([this, client, done = std::move(done)](GamesResult games) {
        SyncResult r;
        r.label = client->label();
        if (!games) {
            r.error = games.error();
            done(r);
            return;
        }

        auto upserted = m_board->upsertFromStore(client->store(), *games);
        if (!upserted) {
            r.error = QStringLiteral("Couldn't save games: %1").arg(upserted.error());
            done(r);
            return;
        }

        r.fetched = int(games->size());
        r.added = upserted->added;
        r.markedMissing = upserted->markedMissing;
        if (games->isEmpty()) {
            r.warning = client->store() == u"steam"
                ? QStringLiteral("Steam returned no games.")
                : QStringLiteral("The store returned no games.");
        }
        done(r);
    });
}

void SyncService::syncAll(std::function<void(QList<SyncResult>)> done)
{
    syncNext(0, std::make_shared<QList<SyncResult>>(), std::move(done));
}

void SyncService::syncNext(qsizetype index, std::shared_ptr<QList<SyncResult>> results,
                           std::function<void(QList<SyncResult>)> done)
{
    while (index < m_clients.size() && !m_clients[index]->isConnected())
        ++index;
    if (index >= m_clients.size()) {
        done(*results);
        return;
    }
    sync(m_clients[index], [this, index, results, done](SyncResult r) {
        results->append(r);
        syncNext(index + 1, results, done);
    });
}
