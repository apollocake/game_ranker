#include "ui/LoginWindow.h"

#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineView>

namespace {

/// Hands each navigation to a callback before it happens; returning true blocks it.
class InterceptingPage : public QWebEnginePage
{
public:
    InterceptingPage(QWebEngineProfile *profile, std::function<bool(const QUrl &)> intercept, QObject *parent)
        : QWebEnginePage(profile, parent)
        , m_intercept(std::move(intercept))
    {
    }

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override
    {
        if (isMainFrame && m_intercept(url))
            return false;
        return QWebEnginePage::acceptNavigationRequest(url, type, isMainFrame);
    }

    // Links that try to open a new window (help pages, "forgot password") open in this one.
    QWebEnginePage *createWindow(WebWindowType) override { return this; }

private:
    std::function<bool(const QUrl &)> m_intercept;
};

} // namespace

LoginWindow::LoginWindow(const QString &title, const QUrl &startUrl, std::function<bool(const QUrl &)> isFinishUrl,
                         QWidget *parent, QWebEngineProfile *profile)
    : QDialog(parent)
    , m_isFinishUrl(std::move(isFinishUrl))
    // Default: an off-the-record profile, so no cookies or cache are kept once the window closes.
    , m_profile(profile ? profile : new QWebEngineProfile(this))
    , m_view(new QWebEngineView(this))
    , m_address(new QLabel(this))
    , m_progress(new QProgressBar(this))
{
    setWindowTitle(title);
    setAttribute(Qt::WA_DeleteOnClose);
    resize(520, 760);

    m_page = new InterceptingPage(m_profile, [this](const QUrl &url) {
        if (!m_isFinishUrl(url))
            return false;
        finish(url);
        return true;
    }, this);
    m_view->setPage(m_page);

    // Show which site this is, so it's clear you're typing your password into the store itself.
    m_address->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_address->setContentsMargins(8, 4, 8, 4);
    m_progress->setMaximumHeight(3);
    m_progress->setTextVisible(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_address);
    layout->addWidget(m_progress);
    layout->addWidget(m_view, 1);

    connect(m_view, &QWebEngineView::urlChanged, this, [this](const QUrl &url) {
        m_address->setText(QStringLiteral("🔒 %1").arg(url.host()));
        if (m_isFinishUrl(url))
            finish(url); // fallback if a redirect slipped past acceptNavigationRequest
    });
    connect(m_view, &QWebEngineView::loadProgress, m_progress, &QProgressBar::setValue);
    connect(m_view, &QWebEngineView::loadStarted, m_progress, &QProgressBar::show);
    connect(m_view, &QWebEngineView::loadFinished, m_progress, &QProgressBar::hide);

    m_view->load(startUrl);
}

LoginWindow::~LoginWindow()
{
    // The page must go before its profile.
    delete m_page;
}

void LoginWindow::finish(const QUrl &url)
{
    if (m_done)
        return;
    m_done = true;
    emit loginRedirected(url);
    accept();
}
