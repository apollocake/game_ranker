#pragma once

#include <QPixmap>
#include <QString>

class QPainter;
class QRect;
class QWidget;

/// How covers look and are dragged, shared by the board and the detail view.
namespace CoverPainting {

inline const QString MimeType = QStringLiteral("application/x-gameranker-game");
constexpr int Radius = 4;
constexpr int DragMargin = 10; ///< Around the cover in dragPicture(), for the ones behind and the number.

/// Fills `rect` with the middle of `cover`, whatever its shape (GOG's are squarer than Steam's).
void drawCover(QPainter &p, const QRect &rect, const QPixmap &cover, const QString &title);

/// A small "G" in the corner.
void drawGroupBadge(QPainter &p, const QRect &cover);

/// What hangs on the pointer while `count` games are dragged.
QPixmap dragPicture(const QWidget *from, const QPixmap &cover, const QString &title, int count);

} // namespace CoverPainting
