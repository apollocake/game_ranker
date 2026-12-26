#pragma once

#include <QDialog>
#include <QUrl>

#include <functional>

class QLabel;
class QProgressBar;
class QWebEnginePage;
class QWebEngineProfile;
class QWebEngineView;

/// A browser window showing a store's own login page. It watches every navigation and, when
/// the store sends the browser to `isFinishUrl`, stops there and emits loginRedirected() with
/// that address (which carries the login result) instead of loading it.
class LoginWindow : public QDialog
{
    Q_OBJECT
public:
    /// With no `profile`, the window uses a private one that forgets everything when it closes.
    LoginWindow(const QString &title, const QUrl &startUrl, std::function<bool(const QUrl &)> isFinishUrl,
                QWidget *parent = nullptr, QWebEngineProfile *profile = nullptr);
    ~LoginWindow() override;

signals:
    void loginRedirected(const QUrl &url);

private:
    void finish(const QUrl &url);

    std::function<bool(const QUrl &)> m_isFinishUrl;
    QWebEngineProfile *m_profile;
    QWebEnginePage *m_page;
    QWebEngineView *m_view;
    QLabel *m_address;
    QProgressBar *m_progress;
    bool m_done = false;
};
