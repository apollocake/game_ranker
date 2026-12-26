#pragma once

#include "core/SteamClient.h"

#include <QObject>

class QWebEngineProfile;

/// The Steam store login, kept in its own persistent browser profile (cookies on disk, like a
/// normal browser), so syncs can read the library without signing in every time.
class SteamSession : public QObject
{
    Q_OBJECT
public:
    explicit SteamSession(QObject *parent = nullptr);
    ~SteamSession() override;

    QWebEngineProfile *profile() const { return m_profile; }

    /// Reads the signed-in user's library from their Games page, using a hidden page.
    void fetchLibrary(SteamClient::LibraryCallback done);

    /// Signs out locally by deleting the session's cookies.
    void clear();

private:
    QWebEngineProfile *m_profile;
};
