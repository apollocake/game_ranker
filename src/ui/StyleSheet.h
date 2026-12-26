#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>

/// Applies the app-wide Qt stylesheet (styles/app.qss).
///
/// Where it's loaded from, in order:
///   1. $GAMERANKER_STYLESHEET, if set;
///   2. styles/app.qss in the source tree, for builds made with GAMERANKER_LIVE_STYLESHEET=ON (the default);
///   3. the copy built into the app (":/styles/app.qss").
/// For 1 and 2 the file is watched and re-applied every time it's saved, so padding, margins, fonts
/// and colors can be tuned while the app is running.
class StyleSheet : public QObject
{
    Q_OBJECT
public:
    explicit StyleSheet(QObject *parent = nullptr);

    QString path() const { return m_path; }
    bool isLive() const { return m_live; }

signals:
    void reloaded(const QString &path);
    void failed(const QString &path);

private:
    void load();
    void watch();

    QString m_path;
    bool m_live = false;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
