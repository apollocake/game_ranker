#pragma once

#include "core/AccountStore.h"
#include "core/BoardStore.h"
#include "core/GameDetails.h"
#include "core/GogClient.h"
#include "core/Reviews.h"
#include "core/SteamClient.h"
#include "core/SyncService.h"

#include <QMainWindow>

#include <memory>

class CoverFlow;
class ImageCache;
class QDialog;
class QLabel;
class QNetworkAccessManager;
class QPushButton;
class Selection;
class SteamSession;

namespace Ui {
class MainWindow;
class SettingsDialog;
}

/// Layout and widgets come from MainWindow.ui and SettingsDialog.ui (edit in Qt Designer); this
/// class wires them up.
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QSqlDatabase db, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    struct StoreBox {
        QLabel *status = nullptr;
        QPushButton *connect = nullptr;
        QPushButton *sync = nullptr;
        QPushButton *disconnect = nullptr;
    };

    void setupUi();
    void setupSettings();
    QWidget *topWindow(); ///< Parent for messages: the settings window while it's open.
    void refreshAccounts();
    void refreshBoard();

    void connectSteam();
    void connectGog();
    void disconnectStore(StoreClient *client);
    void runSync(StoreClient *client); ///< nullptr = all connected stores
    void setBusy(bool busy); ///< While syncing or ranking.
    void showSyncResults(const QList<SyncResult> &results);

    /// Shows one tier up close instead of the board. Both show what's in m_board, so a change made
    /// in one is there in the other.
    void openDetail(const QString &tier);
    void closeDetail();
    bool detailIsOpen() const;
    /// Gets details for the ones of `games` that have none or old ones.
    void fetchDetails(const QList<Game> &games, bool quietly);
    void fetchTierDetails();
    void setPlayed(const QString &id, bool played);

    void moveGames(const QStringList &ids, const QString &list, const QString &beforeId = {});
    void updateCountLabel();
    void rankByReviews();
    void previewRanking(const QList<Game> &games, const ReviewScores &scores);
    void resetBoard();
    void saveBoard();
    void loadBoard();
    int rankedGames() const;
    /// Opens the group window for the selected covers. The group goes where `at` is.
    void editGroup(const QString &at);
    /// What replacing the current ranking costs, beyond the ranking itself.
    QString lossNote() const;
    /// Asks before a ranking is lost, with any groups. Doesn't ask if nothing is ranked.
    bool confirmReplacing(const QString &title, const QString &question, const QString &button);
    void openStorePage(const QString &id);
    void showMenu(const QString &id, const QPoint &globalPosition);

    std::unique_ptr<Ui::MainWindow> m_ui;
    std::unique_ptr<Ui::SettingsDialog> m_settingsUi;
    QDialog *m_settings; ///< Store accounts.

    // Order matters: later members use earlier ones.
    QNetworkAccessManager *m_nam;
    AccountStore m_accounts;
    BoardStore m_board;
    SteamClient m_steam;
    GogClient m_gog;
    DetailsStore m_details;
    SyncService m_sync;

    SteamSession *m_steamSession;
    ImageCache *m_images;
    ImageCache *m_largeCovers; ///< For the detail view.
    ImageCache *m_screenshots;
    Selection *m_selection;
    QMap<QString, CoverFlow *> m_flows; ///< By list name.
    std::pair<qsizetype, qsizetype> m_detailCounts; ///< Shown and all games in the open tier.
    QString m_countText; ///< What the count label says when nothing is selected.

    StoreBox m_steamBox;
    StoreBox m_gogBox;

    bool m_busy = false;
    bool m_fetchingDetails = false;
};
