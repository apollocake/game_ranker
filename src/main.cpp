#include "core/Database.h"
#include "ui/MainWindow.h"
#include "ui/StyleSheet.h"

#include <QApplication>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QStatusBar>

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts); // required by Qt WebEngine
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("GameRanker"));
    QApplication::setApplicationDisplayName(QStringLiteral("Game Ranker"));
    QApplication::setDesktopFileName(QStringLiteral("gameranker")); // matches the installed .desktop file
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/gameranker.svg")));

    auto db = Database::open(Database::defaultPath(), Database::oldPath());
    if (!db) {
        QMessageBox::critical(nullptr, QStringLiteral("Game Ranker"),
                              QStringLiteral("Couldn't open the database at %1:\n\n%2").arg(Database::defaultPath(), db.error()));
        return 1;
    }

    auto *style = new StyleSheet(&app);

    MainWindow window(*db);
    if (style->isLive()) {
        const QString name = QFileInfo(style->path()).fileName();
        QObject::connect(style, &StyleSheet::reloaded, &window, [&window, name] {
            window.statusBar()->showMessage(QStringLiteral("Stylesheet reloaded (%1)").arg(name), 2000);
        });
    }
    window.show();
    return app.exec();
}
