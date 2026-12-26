#pragma once

#include "core/BoardStore.h"
#include "core/StoreClient.h"

#include <functional>
#include <memory>

struct SyncResult {
    QString label;
    int fetched = 0;
    int added = 0;
    int markedMissing = 0;
    QString warning;
    QString error;

    QString summary() const;
};

class SyncService
{
public:
    SyncService(BoardStore *board, QList<StoreClient *> clients);

    void sync(StoreClient *client, std::function<void(SyncResult)> done);
    /// Syncs every connected store, one after another.
    void syncAll(std::function<void(QList<SyncResult>)> done);

private:
    void syncNext(qsizetype index, std::shared_ptr<QList<SyncResult>> results,
                  std::function<void(QList<SyncResult>)> done);

    BoardStore *m_board;
    QList<StoreClient *> m_clients;
};
