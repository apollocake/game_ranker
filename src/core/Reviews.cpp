#include "core/Reviews.h"

#include "core/Http.h"
#include "core/SteamStore.h"

#include <QJsonDocument>

#include <algorithm>
#include <cmath>
#include <memory>

namespace Reviews {

namespace {

/// How many average reviews every game is given on top of its own.
constexpr double PriorCount = 50;

} // namespace

ReviewScores parseSteam(const QJsonArray &storeItems)
{
    ReviewScores scores;
    for (const auto &v : storeItems) {
        const auto item = v.toObject();
        const auto summary = item.value(u"reviews").toObject().value(u"summary_filtered").toObject();
        const int count = summary.value(u"review_count").toInt();
        if (count > 0)
            scores.insert(QStringLiteral("steam:%1").arg(item.value(u"appid").toInteger()),
                          {summary.value(u"percent_positive").toDouble() / 100.0, count});
    }
    return scores;
}

std::optional<ReviewScore> parseGog(const QJsonObject &response)
{
    const double stars = response.value(u"value").toDouble(); // 1 to 5
    const int count = response.value(u"count").toInt();
    if (count <= 0 || stars < 1 || stars > 5)
        return std::nullopt;
    return ReviewScore{(stars - 1) / 4, count};
}

void fetch(QNetworkAccessManager *nam, const QList<Game> &games, std::function<void(std::expected<ReviewScores, QString>)> done)
{
    struct State {
        ReviewScores scores;
        QString error;
        int waiting = 1; // held until every request is sent
    };
    auto state = std::make_shared<State>();
    const auto finishOne = [state, done = std::move(done)](const QString &error) {
        if (state->error.isEmpty())
            state->error = error;
        if (--state->waiting > 0)
            return;
        if (state->error.isEmpty())
            done(state->scores);
        else
            done(std::unexpected(state->error));
    };

    QStringList steam;
    for (const auto &game : games) {
        const QString storeId = game.id.section(u':', 1);
        if (game.store == u"steam") {
            steam.append(storeId);
        } else if (game.store == u"gog") {
            ++state->waiting;
            const QUrl url(QStringLiteral("https://reviews.gog.com/v1/products/%1/averageRating").arg(storeId));
            Http::getJson(nam, Http::request(url), [state, finishOne, id = game.id](std::expected<QJsonDocument, HttpError> result) {
                if (result) {
                    if (const auto score = parseGog(result->object()))
                        state->scores.insert(id, *score);
                }
                const bool unknownGame = !result && result.error().status == 404; // simply has no reviews
                finishOne(result || unknownGame ? QString() : QStringLiteral("Couldn't get review scores from GOG: %1").arg(result.error().message));
            });
        }
    }
    ++state->waiting;
    SteamStore::fetchItems(nam, steam, {{QStringLiteral("include_reviews"), true}}, [state, finishOne](std::expected<QJsonArray, QString> items) {
        if (items)
            state->scores.insert(parseSteam(*items));
        finishOne(items ? QString() : QStringLiteral("Couldn't get review scores from Steam: %1").arg(items.error()));
    });
    finishOne({});
}

const Borders SuggestedBorders{std::sqrt(0.8), std::sqrt(0.6), std::sqrt(0.4), std::sqrt(0.2)};

QList<Scored> score(const QList<Game> &games, const ReviewScores &scores)
{
    QList<Scored> scored;
    double sum = 0;
    for (const auto &game : games) {
        if (scores.contains(game.id)) {
            scored.append({game, scores[game.id]});
            sum += scores[game.id].positive;
        }
    }
    if (scored.isEmpty())
        return scored;

    const double average = sum / double(scored.size());
    for (auto &game : scored) {
        const auto &s = game.score;
        game.value = (s.positive * s.count + average * PriorCount) / (s.count + PriorCount);
    }
    std::stable_sort(scored.begin(), scored.end(), [](const Scored &a, const Scored &b) { return a.value > b.value; });
    const double best = scored.first().value, worst = scored.last().value;
    for (auto &game : scored)
        game.relative = best > worst ? (game.value - worst) / (best - worst) : 1.0;
    return scored;
}

int tierIndex(double relative, const Borders &borders)
{
    const auto border = std::find_if(borders.begin(), borders.end(), [&](double b) { return relative >= b; });
    return int(border - borders.begin());
}

QMap<QString, QStringList> rank(const QList<Scored> &games, const Borders &borders)
{
    QMap<QString, QStringList> lists;
    for (const auto &game : games)
        lists[Lists::Tiers[tierIndex(game.relative, borders)]].append(game.game.id);
    return lists;
}

QString labelTier(const ReviewScore &score)
{
    const int percent = int(std::floor(score.positive * 100 + 1e-6));
    if (percent >= 95 && score.count >= 500)
        return QStringLiteral("S");
    if (percent >= 80 && score.count >= 50)
        return QStringLiteral("A");
    if (percent >= 70)
        return QStringLiteral("B");
    return percent >= 40 ? QStringLiteral("C") : QStringLiteral("D");
}

const Borders LabelBorders{0.8, 0.6, 0.4, 0.2};

QList<Scored> scoreByLabels(const QList<Game> &games, const ReviewScores &scores)
{
    QMap<int, QList<Scored>> labels; // by tier, each best first
    for (const auto &game : score(games, scores))
        labels[int(Lists::Tiers.indexOf(labelTier(game.score)))].append(game);

    QList<Scored> scored;
    for (auto [tier, label] : labels.asKeyValueRange()) {
        const double best = label.first().value, worst = label.last().value;
        for (auto game : label) {
            const double within = best > worst ? (game.value - worst) / (best - worst) : 0.5;
            game.relative = (4 - tier + 0.05 + 0.9 * within) / 5; // a little off the label's limits
            scored.append(game);
        }
    }
    return scored;
}

double valueAt(const QList<Scored> &games, double relative)
{
    if (games.isEmpty())
        return 0;
    const double best = games.first().value, worst = games.last().value;
    return worst + relative * (best - worst);
}

QString percentText(double value)
{
    return QStringLiteral("%1%").arg(std::lround(value * 100));
}

} // namespace Reviews
