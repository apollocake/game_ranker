#pragma once

#include "core/Board.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>

#include <array>
#include <expected>
#include <functional>
#include <optional>

class QNetworkAccessManager;

/// What players think of a game, on the same scale for every store.
struct ReviewScore {
    double positive = 0; ///< 0 (bad) to 1 (great).
    int count = 0;
};

/// Game id -> score. Games without reviews are left out.
using ReviewScores = QHash<QString, ReviewScore>;

/// Public player review scores from Steam and GOG. Needs no sign-in.
namespace Reviews {

/// Fetches scores for all `games`. Fails as a whole if a store can't be reached, so that nobody
/// ranks half a library by accident.
void fetch(QNetworkAccessManager *nam, const QList<Game> &games,
           std::function<void(std::expected<ReviewScores, QString>)> done);

/// A game with its review score, ready to rank.
struct Scored {
    Game game;
    ReviewScore score;
    double value = 0;    ///< 0 to 1. Few reviews pull it toward the library's average, so luck can't win.
    double relative = 0; ///< Place on the line: 0 for the worst game in the library, 1 for the best.
};

/// The games that have a score, best first.
QList<Scored> score(const QList<Game> &games, const ReviewScores &scores);

/// The lowest relative score that still makes it into S, A, B and C. The rest is D. Never rises.
using Borders = std::array<double, 4>;

/// Even steps of 20% after squaring the relative scores. Most games in a library sit close to its
/// best one; squaring spreads them out without changing their order.
extern const Borders SuggestedBorders;

int tierIndex(double relative, const Borders &borders); ///< Into Lists::Tiers.
QMap<QString, QStringList> rank(const QList<Scored> &games, const Borders &borders);

/// The tier for a score, following Steam's review labels: S is Overwhelmingly Positive, A Very
/// Positive, B Positive or Mostly Positive, C Mixed, and D any of the negative ones.
QString labelTier(const ReviewScore &score);

/// Like score(), but each label gets a fifth of the line, so `relative` and the order follow the
/// label first and the score second. Ranking with LabelBorders gives exactly the label tiers.
QList<Scored> scoreByLabels(const QList<Game> &games, const ReviewScores &scores);
extern const Borders LabelBorders;

/// The review score at a relative position among `games`.
double valueAt(const QList<Scored> &games, double relative);
QString percentText(double value); ///< "95%"

ReviewScores parseSteam(const QJsonArray &storeItems);
std::optional<ReviewScore> parseGog(const QJsonObject &response);

} // namespace Reviews
