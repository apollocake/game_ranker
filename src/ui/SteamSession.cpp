#include "ui/SteamSession.h"

#include <QTimer>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>

#include <memory>

namespace {

constexpr int TimeoutMs = 45'000;
constexpr int PollMs = 400;

/// Reads the data Steam embeds in the Games page for its own use. Returns "" until it's there,
/// "signed_out" on the login page, or the JSON that SteamClient::parseLibrary() expects.
const QString ReadLibraryScript = QStringLiteral(R"js((() => {
    if (location.pathname.startsWith('/login'))
        return 'signed_out';
    try {
        const parse = v => typeof v === 'string' ? JSON.parse(v) : v;
        const queries = parse(parse(window.SSR.renderContext).queryData).queries;
        const find = name => queries.find(q => q.queryKey[0] === name);
        const owned = find('OwnedGames');
        if (!Array.isArray(owned.state.data))
            return '';
        return JSON.stringify({
            steamid: String(owned.queryKey[1]),
            persona_name: find('PlayerLinkDetails')?.state?.data?.public_data?.persona_name ?? '',
            games: owned.state.data,
        });
    } catch {
        return '';
    }
})())js");

} // namespace

SteamSession::SteamSession(QObject *parent)
    : QObject(parent)
    , m_profile(new QWebEngineProfile(QStringLiteral("steam"), this))
{
    // Steam's login cookie is a session cookie; keep it across app restarts anyway.
    m_profile->setPersistentCookiesPolicy(QWebEngineProfile::ForcePersistentCookies);
}

SteamSession::~SteamSession()
{
    // Pages must go before their profile.
    qDeleteAll(findChildren<QWebEnginePage *>(Qt::FindDirectChildrenOnly));
}

void SteamSession::fetchLibrary(SteamClient::LibraryCallback done)
{
    auto *page = new QWebEnginePage(m_profile, this);
    auto *poll = new QTimer(page);
    poll->setInterval(PollMs);
    auto loaded = std::make_shared<bool>(false);
    auto finished = std::make_shared<bool>(false);
    auto finish = [page, poll, finished, done](std::expected<SteamClient::Library, QString> result) {
        if (*finished)
            return;
        *finished = true;
        poll->stop();
        page->deleteLater();
        done(std::move(result));
    };

    // The page fills in its data while it loads, so keep checking until it's there.
    connect(poll, &QTimer::timeout, page, [page, finish] {
        page->runJavaScript(ReadLibraryScript, QWebEngineScript::MainWorld, [finish](const QVariant &result) {
            const QString text = result.toString();
            if (text == u"signed_out")
                finish(std::unexpected(SteamClient::SessionExpired));
            else if (!text.isEmpty())
                finish(SteamClient::parseLibrary(text.toUtf8()));
        });
    });
    connect(page, &QWebEnginePage::loadFinished, page, [poll, loaded, finish](bool ok) {
        if (!ok) {
            finish(std::unexpected(QStringLiteral("Couldn't reach Steam. Check your connection and try again.")));
            return;
        }
        *loaded = true;
        poll->start();
    });
    QTimer::singleShot(TimeoutMs, page, [loaded, finish] {
        finish(std::unexpected(*loaded ? SteamClient::PageChanged : QStringLiteral("Steam took too long to respond.")));
    });
    page->load(SteamClient::libraryUrl());
}

void SteamSession::clear()
{
    m_profile->cookieStore()->deleteAllCookies();
}
