#include "ui/StyleSheet.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>

namespace {

const QString BuiltIn = QStringLiteral(":/styles/app.qss");

QString resolvePath()
{
    const QString fromEnv = qEnvironmentVariable("GAMERANKER_STYLESHEET");
    if (!fromEnv.isEmpty())
        return QFileInfo(fromEnv).absoluteFilePath();
#ifdef GAMERANKER_SOURCE_STYLESHEET
    if (QFileInfo::exists(QStringLiteral(GAMERANKER_SOURCE_STYLESHEET)))
        return QStringLiteral(GAMERANKER_SOURCE_STYLESHEET);
#endif
    return BuiltIn;
}

} // namespace

StyleSheet::StyleSheet(QObject *parent)
    : QObject(parent)
    , m_path(resolvePath())
    , m_live(m_path != BuiltIn)
{
    // Editors often save by writing a temp file and renaming it, which fires several events
    // (and drops the watch on the old file). Wait for things to settle, then reload once.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, [this] {
        watch();
        load();
    });

    if (m_live) {
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
        watch();
    }
    load();
}

void StyleSheet::watch()
{
    const QString dir = QFileInfo(m_path).absolutePath();
    if (!m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFileInfo::exists(m_path) && !m_watcher.files().contains(m_path))
        m_watcher.addPath(m_path);
}

void StyleSheet::load()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // Mid-save the file can briefly not exist; keep the current style and wait for the next event.
        emit failed(m_path);
        return;
    }
    qApp->setStyleSheet(QString::fromUtf8(file.readAll()));
    emit reloaded(m_path);
}
