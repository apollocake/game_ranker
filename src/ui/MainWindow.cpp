#include "ui/MainWindow.h"

#include "core/Reviews.h"
#include "core/SaveFile.h"
#include "core/TitleSearch.h"
#include "ui/CoverFlow.h"
#include "ui/DetailList.h"
#include "ui/DetailRow.h"
#include "ui/DetailView.h"
#include "ui/GroupDialog.h"
#include "ui/ImageCache.h"
#include "ui/LoginWindow.h"
#include "ui/RankDialog.h"
#include "ui/Selection.h"
#include "ui/SelectionBox.h"
#include "ui/SteamSession.h"
#include "ui_MainWindow.h"
#include "ui_SettingsDialog.h"

#include <QCloseEvent>
#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QSettings>
#include <QShortcut>
#include <QStandardPaths>

#include <algorithm>

namespace {
constexpr int StatusTimeoutMs = 10'000;
} // namespace

MainWindow::MainWindow(QSqlDatabase db, QWidget *parent)
    : QMainWindow(parent)
    , m_ui(std::make_unique<Ui::MainWindow>())
    , m_settingsUi(std::make_unique<Ui::SettingsDialog>())
    , m_settings(new QDialog(this))
    , m_nam(new QNetworkAccessManager(this))
    , m_accounts(db)
    , m_board(db)
    , m_steam(m_nam, &m_accounts)
    , m_gog(m_nam, &m_accounts)
    , m_details(m_nam, db)
    , m_sync(&m_board, {&m_steam, &m_gog})
    , m_steamSession(new SteamSession(this))
    , m_images(new ImageCache(CoverFlow::CoverSize, 2000, QStringLiteral("covers"), this))
    , m_largeCovers(new ImageCache(DetailRow::CoverSize, 60, QStringLiteral("large-covers"), this))
    , m_screenshots(new ImageCache(DetailRow::ScreenshotSize, 80, QStringLiteral("screenshots"), this))
    , m_selection(new Selection(this))
{
    m_steam.setLibraryProvider([this](SteamClient::LibraryCallback done) { m_steamSession->fetchLibrary(std::move(done)); });

    setupUi();
    refreshAccounts();
    refreshBoard();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    if (!m_ui->splitter->restoreState(settings.value(QStringLiteral("window/boardSplitter")).toByteArray()))
        m_ui->splitter->setSizes({500, 240});

    const auto board = m_board.board();
    if (std::all_of(board.begin(), board.end(), [](const GameList &list) { return list.items.isEmpty(); }))
        statusBar()->showMessage(QStringLiteral("No games yet. Open Settings to connect Steam or GOG and import your library."));
}

MainWindow::~MainWindow() = default;

void MainWindow::closeEvent(QCloseEvent *event)
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/boardSplitter"), m_ui->splitter->saveState());
    QMainWindow::closeEvent(event);
}

// ---------- UI ----------

void MainWindow::setupUi()
{
    m_ui->setupUi(this);
    setupSettings();
    m_ui->splitter->setStretchFactor(0, 1);
    m_ui->splitter->setStretchFactor(1, 0);
    connect(m_ui->searchEdit, &QLineEdit::textChanged, this, &MainWindow::refreshBoard);
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, this, [this] {
        auto *search = detailIsOpen() ? m_ui->detail->searchEdit() : m_ui->searchEdit;
        search->setFocus();
        search->selectAll();
    });
    connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, [this] {
        if (detailIsOpen())
            closeDetail();
        else if (m_selection->ids().isEmpty())
            m_ui->searchEdit->clear();
        else
            m_selection->clear();
    });
    connect(m_selection, &Selection::changed, this, &MainWindow::updateCountLabel);
    connect(m_ui->unplayedCheck, &QCheckBox::toggled, this, &MainWindow::refreshBoard);
    connect(m_ui->rankButton, &QPushButton::clicked, this, &MainWindow::rankByReviews);
    connect(m_ui->resetButton, &QPushButton::clicked, this, &MainWindow::resetBoard);
    m_ui->saveButton->setShortcut(Qt::CTRL | Qt::Key_S);
    m_ui->loadButton->setShortcut(Qt::CTRL | Qt::Key_O);
    connect(m_ui->saveButton, &QPushButton::clicked, this, &MainWindow::saveBoard);
    connect(m_ui->loadButton, &QPushButton::clicked, this, &MainWindow::loadBoard);
    connect(m_ui->syncAllButton, &QPushButton::clicked, this, [this] { runSync(nullptr); });

    m_flows = {{QStringLiteral("S"), m_ui->tierS}, {QStringLiteral("A"), m_ui->tierA}, {QStringLiteral("B"), m_ui->tierB},
               {QStringLiteral("C"), m_ui->tierC}, {QStringLiteral("D"), m_ui->tierD}, {Lists::Tray, m_ui->tray}};
    for (const auto &[list, flow] : m_flows.asKeyValueRange()) {
        flow->setImages(m_images);
        flow->setSelection(m_selection);
        connect(flow, &CoverFlow::dropped, this, [this, list](const QStringList &ids, const QString &beforeId) { moveGames(ids, list, beforeId); });
        connect(flow, &CoverFlow::menuRequested, this, &MainWindow::showMenu);
        connect(flow, &CoverFlow::labelClicked, this, [this, list] { openDetail(list); });
    }

    new SelectionBox(m_ui->boardArea, m_selection);
    new SelectionBox(m_ui->trayArea, m_selection);

    auto *detail = m_ui->detail;
    detail->hide();
    detail->list()->setUp(m_largeCovers, m_screenshots, m_selection);
    connect(detail, &DetailView::backRequested, this, &MainWindow::closeDetail);
    connect(detail->list(), &DetailList::moveRequested, this,
            [this, detail](const QStringList &ids, const QString &beforeId) { moveGames(ids, detail->tier(), beforeId); });
    connect(detail->list(), &DetailList::menuRequested, this, &MainWindow::showMenu);
    // The same filters as on the board.
    connect(detail->searchEdit(), &QLineEdit::textChanged, m_ui->searchEdit, &QLineEdit::setText);
    connect(m_ui->searchEdit, &QLineEdit::textChanged, detail->searchEdit(), &QLineEdit::setText);
    connect(detail->unplayedCheck(), &QCheckBox::toggled, m_ui->unplayedCheck, &QCheckBox::setChecked);
    connect(m_ui->unplayedCheck, &QCheckBox::toggled, detail->unplayedCheck(), &QCheckBox::setChecked);
}

void MainWindow::setupSettings()
{
    m_settingsUi->setupUi(m_settings);
    m_steamBox = {m_settingsUi->steamStatus, m_settingsUi->steamConnect, m_settingsUi->steamSync, m_settingsUi->steamDisconnect};
    m_gogBox = {m_settingsUi->gogStatus, m_settingsUi->gogConnect, m_settingsUi->gogSync, m_settingsUi->gogDisconnect};

    m_ui->settingsButton->setShortcut(Qt::CTRL | Qt::Key_Comma);
    connect(m_ui->settingsButton, &QPushButton::clicked, m_settings, &QDialog::open);
    connect(m_settingsUi->closeButton, &QPushButton::clicked, m_settings, &QDialog::accept);
    // The status bar is behind this window, so repeat its messages here.
    connect(statusBar(), &QStatusBar::messageChanged, m_settingsUi->messageLabel, &QLabel::setText);

    connect(m_settingsUi->steamConnect, &QPushButton::clicked, this, &MainWindow::connectSteam);
    connect(m_settingsUi->steamSync, &QPushButton::clicked, this, [this] { runSync(&m_steam); });
    connect(m_settingsUi->steamDisconnect, &QPushButton::clicked, this, [this] { disconnectStore(&m_steam); });
    connect(m_settingsUi->gogConnect, &QPushButton::clicked, this, &MainWindow::connectGog);
    connect(m_settingsUi->gogSync, &QPushButton::clicked, this, [this] { runSync(&m_gog); });
    connect(m_settingsUi->gogDisconnect, &QPushButton::clicked, this, [this] { disconnectStore(&m_gog); });
}

QWidget *MainWindow::topWindow()
{
    return m_settings->isVisible() ? m_settings : static_cast<QWidget *>(this);
}

void MainWindow::refreshAccounts()
{
    const auto update = [](StoreBox &b, StoreClient &client, const std::optional<StoreAccount> &account) {
        const bool connected = client.isConnected();
        QString status = QStringLiteral("Not connected");
        if (connected) {
            status = QStringLiteral("✓ Connected");
            if (account && !account->displayName.isEmpty())
                status += QStringLiteral(" as %1").arg(account->displayName);
        }
        b.status->setText(status);
        b.connect->setVisible(!connected);
        b.sync->setVisible(connected);
        b.disconnect->setVisible(connected);
    };
    update(m_steamBox, m_steam, m_accounts.account(m_steam.store()));
    update(m_gogBox, m_gog, m_accounts.account(m_gog.store()));
}

void MainWindow::refreshBoard()
{
    const bool unplayedOnly = m_ui->unplayedCheck->isChecked();
    const TitleSearch search(m_ui->searchEdit->text());
    auto board = m_board.board();
    qsizetype shown = 0;
    QSet<QString> owned;
    for (auto &list : board) {
        for (const auto &item : std::as_const(list.items))
            owned.insert(item.id);
        const auto all = list.items;
        list.items.removeIf([&](const Item &item) {
            const bool found = search.matches(item.title)
                               || std::any_of(item.group.begin(), item.group.end(), [&](const Game &game) { return search.matches(game.title); });
            return (unplayedOnly && item.played) || !found;
        });
        shown += list.items.size();
        m_flows[list.name]->setItems(list.items);
        if (detailIsOpen() && list.name == m_ui->detail->tier()) {
            m_ui->detail->list()->setItems(all, list.items);
            m_detailCounts = {list.items.size(), all.size()};
        }
    }
    if (search.isEmpty()) {
        const auto n = board.last().items.size(); // the tray
        m_countText = QStringLiteral("%1%2 %3 to rank").arg(n)
                                      .arg(unplayedOnly ? QStringLiteral(" unplayed") : QString(), n == 1 ? QStringLiteral("game") : QStringLiteral("games"));
    } else {
        m_countText = shown == 1 ? QStringLiteral("1 match") : QStringLiteral("%1 matches").arg(shown);
    }
    m_selection->keepOnly(owned);
    updateCountLabel();
    m_ui->resetButton->setEnabled(!m_busy && rankedGames() > 0);
}

// ---------- Accounts ----------

void MainWindow::connectSteam()
{
    // Uses the persistent Steam session profile: if you're still signed in, the window
    // finishes straight away.
    auto *login = new LoginWindow(QStringLiteral("Sign in to Steam"), SteamClient::loginUrl(),
                                  &SteamClient::isSignedInUrl, topWindow(), m_steamSession->profile());
    connect(login, &LoginWindow::loginRedirected, this, [this] {
        statusBar()->showMessage(QStringLiteral("Connecting Steam…"));
        m_steam.connectAccount([self = QPointer(this)](std::expected<StoreAccount, QString> result) {
            if (!self)
                return;
            self->refreshAccounts();
            if (!result) {
                self->statusBar()->clearMessage();
                QMessageBox::warning(self->topWindow(), QStringLiteral("Steam"), result.error());
                return;
            }
            self->runSync(&self->m_steam);
        });
    });
    login->open();
}

void MainWindow::connectGog()
{
    auto *login = new LoginWindow(QStringLiteral("Log in to GOG"), GogClient::loginUrl(),
                                  &GogClient::isLoginSuccessUrl, topWindow());
    connect(login, &LoginWindow::loginRedirected, this, [this](const QUrl &url) {
        auto code = GogClient::codeFromUrl(url);
        if (!code) {
            QMessageBox::warning(topWindow(), QStringLiteral("GOG"), QStringLiteral("GOG didn't return a login code. Please try again."));
            return;
        }
        statusBar()->showMessage(QStringLiteral("Connecting GOG…"));
        m_gog.completeLogin(*code, [self = QPointer(this)](std::expected<StoreAccount, QString> result) {
            if (!self)
                return;
            self->refreshAccounts();
            if (!result) {
                self->statusBar()->clearMessage();
                QMessageBox::warning(self->topWindow(), QStringLiteral("GOG"), result.error());
                return;
            }
            self->runSync(&self->m_gog);
        });
    });
    login->open();
}

void MainWindow::disconnectStore(StoreClient *client)
{
    const auto answer = QMessageBox::question(
        topWindow(), QStringLiteral("Disconnect %1").arg(client->label()),
        QStringLiteral("Disconnect %1? Your games, ratings and notes are kept.").arg(client->label()));
    if (answer != QMessageBox::Yes)
        return;
    m_accounts.removeAccount(client->store());
    if (client == &m_steam)
        m_steamSession->clear();
    refreshAccounts();
    statusBar()->showMessage(QStringLiteral("%1 disconnected.").arg(client->label()), StatusTimeoutMs);
}

// ---------- Sync ----------

void MainWindow::runSync(StoreClient *client)
{
    if (m_busy)
        return;
    setBusy(true);
    statusBar()->showMessage(client ? QStringLiteral("Importing your %1 library…").arg(client->label())
                                    : QStringLiteral("Syncing all stores…"));

    auto finished = [self = QPointer(this)](QList<SyncResult> results) {
        if (!self)
            return;
        self->setBusy(false);
        self->showSyncResults(results);
    };

    if (client)
        m_sync.sync(client, [finished](SyncResult r) { finished({r}); });
    else
        m_sync.syncAll(finished);
}

void MainWindow::setBusy(bool busy)
{
    m_busy = busy;
    for (auto *b : {m_ui->syncAllButton, m_ui->rankButton, m_ui->loadButton, m_steamBox.sync, m_gogBox.sync})
        b->setEnabled(!busy);
    refreshBoard(); // also decides about the reset button
}

void MainWindow::showSyncResults(const QList<SyncResult> &results)
{
    if (results.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("No stores connected yet. Open Settings to connect Steam or GOG."), StatusTimeoutMs);
        return;
    }
    QStringList lines;
    bool problem = false;
    for (const auto &r : results) {
        lines << r.summary();
        problem = problem || !r.error.isEmpty() || !r.warning.isEmpty();
    }
    if (problem)
        QMessageBox::warning(topWindow(), QStringLiteral("Sync"), lines.join(u'\n'));
    statusBar()->showMessage(lines.join(QStringLiteral("  ·  ")), StatusTimeoutMs);

    QList<Game> games;
    for (const auto &list : m_board.board()) {
        for (const auto &item : list.items)
            games += item.games();
    }
    fetchDetails(games, true);
}

// ---------- Detail view ----------

bool MainWindow::detailIsOpen() const
{
    return !m_ui->detail->isHidden();
}

void MainWindow::openDetail(const QString &tier)
{
    m_selection->clear();
    m_ui->detail->list()->setDetails(m_details.all());
    m_ui->splitter->hide();
    m_ui->detail->show();
    m_ui->detail->setTier(tier);
    refreshBoard();
    m_ui->detail->setFocus(); // or the search box would take it
    fetchTierDetails();
}

void MainWindow::closeDetail()
{
    m_selection->clear();
    m_ui->detail->hide();
    m_ui->splitter->show();
    refreshBoard();
}

void MainWindow::fetchTierDetails()
{
    QList<Game> games;
    for (const auto &list : m_board.board()) {
        if (list.name == m_ui->detail->tier())
            games.append(QList<Game>(list.items.begin(), list.items.end()));
    }
    fetchDetails(games, false);
}

void MainWindow::fetchDetails(const QList<Game> &games, bool quietly)
{
    const auto missing = m_details.outdated(games);
    if (m_fetchingDetails || missing.isEmpty())
        return;
    m_fetchingDetails = true;
    const QString message = QStringLiteral("Getting details for %1 games…").arg(missing.size());
    if (!quietly)
        statusBar()->showMessage(message);
    const QString tier = detailIsOpen() ? m_ui->detail->tier() : QString();
    m_details.fetch(missing, [self = QPointer(this), message, quietly, tier](const QString &error) {
        if (!self)
            return;
        self->m_fetchingDetails = false;
        if (self->statusBar()->currentMessage() == message)
            self->statusBar()->clearMessage();
        if (!quietly && !error.isEmpty())
            self->statusBar()->showMessage(error, StatusTimeoutMs);
        if (!self->detailIsOpen())
            return;
        self->m_ui->detail->list()->setDetails(self->m_details.all());
        if (self->m_ui->detail->tier() != tier) // opened meanwhile. Not for the same one: it may keep failing
            self->fetchTierDetails();
    });
}

// ---------- Games ----------

void MainWindow::updateCountLabel()
{
    // The selection can include games that are filtered out or scrolled away, so always say how many.
    const auto n = m_selection->ids().size();
    if (detailIsOpen())
        m_ui->detail->setCounts(m_detailCounts.first, m_detailCounts.second, n);
    m_ui->countLabel->setText(n == 0 ? m_countText : QStringLiteral("%1 selected · %2").arg(n).arg(m_countText));
}

void MainWindow::moveGames(const QStringList &ids, const QString &list, const QString &beforeId)
{
    if (list == Lists::Tray) {
        QStringList groups;
        for (const auto &id : ids) {
            if (const auto item = m_board.item(id); item && item->isGroup())
                groups.append(item->title);
        }
        if (!groups.isEmpty()) {
            QMessageBox box(QMessageBox::Question, QStringLiteral("Back to the tray"),
                            groups.size() == 1 ? QStringLiteral("Break up the group \"%1\"?").arg(groups.first())
                                               : QStringLiteral("Break up %1 groups?").arg(groups.size()),
                            QMessageBox::Cancel, this);
            box.setInformativeText(QStringLiteral("The tray only holds single games, so they go back separately."));
            auto *go = box.addButton(QStringLiteral("Break up"), QMessageBox::AcceptRole);
            box.setDefaultButton(QMessageBox::Cancel);
            box.exec();
            if (box.clickedButton() != go)
                return;
        }
    }
    if (auto moved = m_board.move(ids, list, beforeId); !moved)
        statusBar()->showMessage(moved.error(), StatusTimeoutMs);
    else
        m_selection->clear();
    refreshBoard();
}

int MainWindow::rankedGames() const
{
    int n = 0;
    for (const auto &list : m_board.board()) {
        for (const auto &item : list.items)
            n += list.name == Lists::Tray ? 0 : int(item.games().size());
    }
    return n;
}

void MainWindow::editGroup(const QString &at)
{
    // The selected covers in board order, with groups opened up.
    QList<Game> games;
    QList<Item> groups;
    QString mainGame = at;
    for (const auto &list : m_board.board()) {
        for (const auto &item : list.items) {
            if (!m_selection->contains(item.id))
                continue;
            games += item.games();
            if (item.isGroup())
                groups.append(item);
        }
    }
    // Editing one group, or adding games to it, keeps its name.
    const QString title = groups.size() == 1 ? groups.first().title : QString();
    if (groups.size() == 1)
        mainGame = groups.first().id;
    if (games.size() < 2)
        return;

    GroupDialog dialog(games, mainGame, title, m_images, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const bool ungroup = dialog.outcome() == GroupDialog::Ungroup;
    const auto done = ungroup ? m_board.setGroup(groups.first().id, {}, {}) : m_board.setGroup(at, dialog.games(), dialog.title());
    if (!done)
        QMessageBox::warning(this, dialog.windowTitle(), done.error());
    else
        m_selection->clear();
    refreshBoard();
}

QString MainWindow::lossNote() const
{
    int groups = 0;
    for (const auto &list : m_board.board())
        groups += int(std::count_if(list.items.begin(), list.items.end(), [](const Item &item) { return item.isGroup(); }));
    const bool filtered = m_ui->unplayedCheck->isChecked() || !TitleSearch(m_ui->searchEdit->text()).isEmpty();
    return (groups == 0 ? QString() : groups == 1 ? QStringLiteral("Your group will be lost too. ") : QStringLiteral("Your %1 groups will be lost too. ").arg(groups))
           + (filtered ? QStringLiteral("That includes the games that are hidden now. ") : QString())
           + QStringLiteral("This can't be undone, so save your board first if you want to keep it.");
}

bool MainWindow::confirmReplacing(const QString &title, const QString &question, const QString &button)
{
    const int n = rankedGames();
    if (n == 0)
        return true;
    QMessageBox box(QMessageBox::Warning, title, question.arg(n == 1 ? QStringLiteral("1 game") : QStringLiteral("%1 games").arg(n)),
                    QMessageBox::Cancel, this);
    box.setInformativeText(lossNote());
    auto *go = box.addButton(button, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == go;
}

void MainWindow::rankByReviews()
{
    if (m_busy)
        return;
    QList<Game> games;
    for (const auto &list : m_board.board()) {
        for (const auto &item : list.items)
            games += item.games();
    }
    setBusy(true);
    statusBar()->showMessage(QStringLiteral("Getting player reviews from Steam and GOG…"));
    Reviews::fetch(m_nam, games, [self = QPointer(this), games](std::expected<ReviewScores, QString> scores) {
        if (!self)
            return;
        self->setBusy(false);
        self->statusBar()->clearMessage();
        if (!scores)
            QMessageBox::warning(self, QStringLiteral("Rank by reviews"), scores.error() + QStringLiteral("\n\nYour ranking hasn't changed."));
        else {
            (void)self->m_details.saveReviews(*scores); // they're here anyway, so the detail view can have them
            self->previewRanking(games, *scores);
        }
    });
}

void MainWindow::previewRanking(const QList<Game> &games, const ReviewScores &scores)
{
    const auto scored = Reviews::score(games, scores);
    if (scored.isEmpty()) {
        statusBar()->showMessage(QStringLiteral("None of your games has player reviews."), StatusTimeoutMs);
        return;
    }
    // The borders are relative to the library, so the ones from last time still fit when it changes.
    // Steam's labels always start at Steam's own limits.
    const QString key = QStringLiteral("reviews/borders");
    const QString labelsKey = QStringLiteral("reviews/steamLabels");
    Reviews::Borders borders = Reviews::SuggestedBorders;
    if (const auto saved = QSettings().value(key).toList(); saved.size() == qsizetype(borders.size())) {
        Reviews::Borders last;
        std::transform(saved.begin(), saved.end(), last.begin(), [](const QVariant &v) { return v.toDouble(); });
        if (std::is_sorted(last.rbegin(), last.rend()) && last.back() >= 0 && last.front() <= 1)
            borders = last;
    }

    const int ranked = rankedGames();
    const QString warning = ranked == 0 ? QString()
                                        : QStringLiteral("This replaces your ranking of %1. ").arg(ranked == 1 ? QStringLiteral("1 game") : QStringLiteral("%1 games").arg(ranked)) + lossNote();
    const int left = int(games.size() - scored.size());
    RankDialog dialog(scored, borders, Reviews::scoreByLabels(games, scores), QSettings().value(labelsKey, false).toBool(), left, warning,
                      m_images, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    borders = dialog.borders();
    QSettings().setValue(key, QVariantList(borders.begin(), borders.end()));
    QSettings().setValue(labelsKey, dialog.usesLabels());
    if (auto done = m_board.setTiers(dialog.tiers()); !done) {
        QMessageBox::warning(this, dialog.windowTitle(), done.error());
        return;
    }
    m_selection->clear();
    refreshBoard();
    statusBar()->showMessage(QStringLiteral("Ranked %1 games by player reviews.").arg(scored.size())
                                 + (left > 0 ? QStringLiteral(" %1 without reviews went to the tray.").arg(left) : QString()),
                             StatusTimeoutMs);
}

void MainWindow::resetBoard()
{
    if (m_busy || !confirmReplacing(QStringLiteral("Reset"), QStringLiteral("Clear your ranking of %1? They all go back to the tray."),
                                    QStringLiteral("Clear ranking")))
        return;
    if (auto done = m_board.setTiers({}); !done)
        QMessageBox::warning(this, QStringLiteral("Reset"), done.error());
    else
        statusBar()->showMessage(QStringLiteral("Ranking cleared."), StatusTimeoutMs);
    refreshBoard();
}

namespace {

/// A file dialog for saves. Starts in the folder used last, or in "saves" next to the app's data.
QString pickSave(QWidget *parent, QFileDialog::AcceptMode mode, const QString &suggestion)
{
    const QString folderKey = QStringLiteral("saves/folder");
    QString folder = QSettings().value(folderKey).toString();
    if (folder.isEmpty() || !QDir(folder).exists()) {
        folder = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("saves"));
        QDir().mkpath(folder);
    }
    QFileDialog dialog(parent, mode == QFileDialog::AcceptSave ? QStringLiteral("Save board") : QStringLiteral("Load board"), folder,
                       QStringLiteral("Game Ranker saves (*.%1)").arg(SaveFile::Suffix));
    dialog.setAcceptMode(mode);
    dialog.setFileMode(mode == QFileDialog::AcceptSave ? QFileDialog::AnyFile : QFileDialog::ExistingFile);
    dialog.setDefaultSuffix(SaveFile::Suffix);
    if (!suggestion.isEmpty())
        dialog.selectFile(suggestion);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
        return {};
    QString path = dialog.selectedFiles().first();
    // The dialog takes the end of a name like "v1.2" for a suffix and adds none of its own.
    const QString ending = u'.' + SaveFile::Suffix;
    if (mode == QFileDialog::AcceptSave && !path.endsWith(ending)) {
        path += ending;
        if (QFile::exists(path)
            && QMessageBox::question(parent, QStringLiteral("Save board"), QStringLiteral("\"%1\" already exists. Replace it?").arg(QFileInfo(path).fileName()))
                   != QMessageBox::Yes)
            return {};
    }
    QSettings().setValue(folderKey, QFileInfo(path).absolutePath());
    return path;
}

} // namespace

void MainWindow::saveBoard()
{
    const QString path = pickSave(this, QFileDialog::AcceptSave,
                                  QStringLiteral("Game Ranker %1.%2").arg(QDate::currentDate().toString(Qt::ISODate), SaveFile::Suffix));
    if (path.isEmpty())
        return;
    if (auto done = SaveFile::write(path, m_board.snapshot()); !done)
        QMessageBox::warning(this, QStringLiteral("Save board"), QStringLiteral("Couldn't save your board: %1").arg(done.error()));
    else
        statusBar()->showMessage(QStringLiteral("Saved as \"%1\".").arg(QFileInfo(path).completeBaseName()), StatusTimeoutMs);
}

void MainWindow::loadBoard()
{
    if (m_busy)
        return;
    const QString path = pickSave(this, QFileDialog::AcceptOpen, {});
    if (path.isEmpty())
        return;
    const QString name = QFileInfo(path).completeBaseName();
    const auto fail = [&](const QString &error) {
        QMessageBox::warning(this, QStringLiteral("Load board"),
                             QStringLiteral("Couldn't load \"%1\": %2\n\nYour board hasn't changed.").arg(name, error));
    };
    const auto save = SaveFile::read(path);
    if (!save) {
        fail(save.error());
        return;
    }
    if (!confirmReplacing(QStringLiteral("Load board"), QStringLiteral("Replace your ranking of %1 with this save?"), QStringLiteral("Load save")))
        return;
    const auto skipped = m_board.restore(*save);
    if (!skipped) {
        fail(skipped.error());
        return;
    }
    m_selection->clear();
    refreshBoard();
    const QString note = *skipped == 0 ? QString() : *skipped == 1 ? QStringLiteral(" 1 game in it isn't in your library.")
                                                                   : QStringLiteral(" %1 games in it aren't in your library.").arg(*skipped);
    statusBar()->showMessage(QStringLiteral("Loaded \"%1\".").arg(name) + note, StatusTimeoutMs);
}

void MainWindow::openStorePage(const QString &id)
{
    const auto game = m_board.game(id);
    if (game && !game->storeUrl.isEmpty())
        QDesktopServices::openUrl(QUrl(game->storeUrl));
}

void MainWindow::setPlayed(const QString &id, bool played)
{
    const auto item = m_board.item(id);
    if (!item)
        return;
    // One played game makes the group count as played, so unticking has to clear them all.
    for (const auto &game : played ? QList<Game>{item->games().first()} : item->games()) {
        if (auto done = m_board.setPlayed(game.id, played); !done)
            statusBar()->showMessage(done.error(), StatusTimeoutMs);
    }
    refreshBoard();
}

void MainWindow::showMenu(const QString &id, const QPoint &globalPosition)
{
    const auto item = m_board.item(id);
    if (!item)
        return;
    QString from;
    for (const auto &list : m_board.board()) {
        if (std::any_of(list.items.begin(), list.items.end(), [&](const Item &other) { return other.id == id; }))
            from = list.name;
    }
    const QStringList ids = m_selection->ids().values();
    const bool several = ids.size() > 1;
    const QString what = several ? QStringLiteral("Move %1 items to").arg(ids.size()) : QStringLiteral("Move to");
    QMenu menu(this);
    for (const auto &list : Lists::All) {
        auto *action = menu.addAction(QStringLiteral("%1 %2").arg(what, list == Lists::Tray ? QStringLiteral("the tray") : list),
                                      this, [this, ids, list] { moveGames(ids, list); });
        action->setEnabled(several || list != from);
    }
    menu.addSeparator();

    if (several || item->isGroup()) {
        auto *group = menu.addAction(several ? QStringLiteral("Group…") : QStringLiteral("Edit group…"), this, [this, id] { editGroup(id); });
        const auto tray = m_board.board().last().items;
        group->setEnabled(std::none_of(tray.begin(), tray.end(), [&](const Item &unranked) { return ids.contains(unranked.id); }));
    }
    if (!several) {
        auto *played = menu.addAction(QStringLiteral("Played"), this, [this, id](bool on) { setPlayed(id, on); });
        played->setCheckable(true);
        played->setChecked(item->played);
        auto *open = menu.addAction(QStringLiteral("Open store page"), this, [this, id] { openStorePage(id); });
        open->setEnabled(!item->storeUrl.isEmpty());
    }
    menu.exec(globalPosition);
}
