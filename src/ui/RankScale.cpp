#include "ui/RankScale.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include <cmath>

namespace {

constexpr int Margin = 36;
constexpr int ChipHeight = 40;
constexpr int BarsTop = ChipHeight + 8;
constexpr int BarsHeight = 70;
constexpr int BandHeight = 14;
constexpr int KnobHeight = 18;
constexpr int KnobRows = 3;
constexpr int KnobWidth = 42;
constexpr int BarWidth = 8;
constexpr double KeyStep = 0.005;

/// Same as the tier labels in styles/app.qss.
const QColor TierColors[] = {QColor(0xff7f7f), QColor(0xffbf7f), QColor(0xffdf80), QColor(0xffff7f), QColor(0xbfff7f)};
const QColor Ink(0x1d1d1f);

} // namespace

RankScale::RankScale(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void RankScale::setGames(const QList<Reviews::Scored> &games, bool labels)
{
    m_games = games;
    m_labels = labels;
    update();
}

void RankScale::setBorders(const Reviews::Borders &borders)
{
    m_borders = borders;
    update();
    emit changed();
}

QRect RankScale::line() const
{
    return {Margin, BarsTop + BarsHeight, width() - 2 * Margin, BandHeight};
}

int RankScale::xOf(double relative) const
{
    return line().left() + int(std::lround(relative * line().width()));
}

void RankScale::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QColor text = palette().color(QPalette::WindowText);
    QFont bold = font();
    bold.setBold(true);

    // How many games each tier gets. D is on the left, like the low scores below.
    int counts[5] = {};
    for (const auto &game : m_games)
        ++counts[Reviews::tierIndex(game.relative, m_borders)];
    const int chipWidth = (line().width() - 4 * 8) / 5;
    for (int i = 0; i < 5; ++i) {
        const int tier = 4 - i;
        const QRect chip(line().left() + i * (chipWidth + 8), 0, chipWidth, ChipHeight);
        p.setPen(Qt::NoPen);
        p.setBrush(TierColors[tier]);
        p.drawRoundedRect(chip, 4, 4);
        p.setPen(Ink);
        p.setFont(bold);
        p.drawText(chip.adjusted(0, 3, 0, -ChipHeight / 2), Qt::AlignCenter, Lists::Tiers[tier]);
        p.setFont(font());
        p.drawText(chip.adjusted(0, ChipHeight / 2 - 3, 0, 0), Qt::AlignCenter,
                   counts[tier] == 1 ? QStringLiteral("1 game") : QStringLiteral("%1 games").arg(counts[tier]));
    }

    // Games per score.
    QList<int> bars(line().width() / BarWidth + 1, 0);
    for (const auto &game : m_games)
        ++bars[qBound(0, int(game.relative * line().width()) / BarWidth, int(bars.size()) - 1)];
    const int most = qMax(1, *std::max_element(bars.begin(), bars.end()));
    QColor bar = text;
    bar.setAlphaF(0.45f);
    for (int i = 0; i < bars.size(); ++i) {
        if (bars[i] == 0)
            continue;
        const int height = qMax(3, bars[i] * BarsHeight / most);
        p.fillRect(QRect(line().left() + i * BarWidth, line().top() - height, BarWidth - 1, height), bar);
    }

    // The tiers along the line, then the anchors on their borders.
    int right = line().right() + 1;
    for (int tier = 0; tier < 5; ++tier) {
        const int left = tier < 4 ? xOf(m_borders[tier]) : line().left();
        p.fillRect(QRect(left, line().top(), right - left, BandHeight), TierColors[tier]);
        right = left;
    }
    const int knobs = line().bottom() + 8;
    int lastX[KnobRows];
    std::fill(std::begin(lastX), std::end(lastX), 2 * width());
    QRect knobRects[4];
    for (int i = 0; i < 4; ++i) {
        // Numbers that would overlap go to the next row.
        const int x = xOf(m_borders[i]);
        int row = 0;
        while (row < KnobRows - 1 && lastX[row] - x < KnobWidth + 4)
            ++row;
        lastX[row] = x;
        knobRects[i] = QRect(x - KnobWidth / 2, knobs + row * (KnobHeight + 2), KnobWidth, KnobHeight);
    }
    const auto anchorColor = [&](int i) { return i == m_active ? palette().color(QPalette::Highlight) : text; };
    for (int i = 0; i < 4; ++i) { // all the lines first, so that none runs across another anchor's number
        const int x = xOf(m_borders[i]);
        p.setPen(QPen(anchorColor(i), i == m_active ? 3 : 2));
        p.drawLine(x, BarsTop, x, knobRects[i].top());
    }
    for (int i = 0; i < 4; ++i) {
        const bool active = i == m_active;
        p.setPen(Qt::NoPen);
        p.setBrush(anchorColor(i));
        p.drawRoundedRect(knobRects[i], 5, 5);
        p.setPen(active ? palette().color(QPalette::HighlightedText) : palette().color(QPalette::Window));
        p.setFont(active ? bold : font());
        p.drawText(knobRects[i], Qt::AlignCenter,
                   m_labels ? Lists::Tiers[i + 1] + QStringLiteral(" | ") + Lists::Tiers[i] : Reviews::percentText(Reviews::valueAt(m_games, m_borders[i])));
    }
    p.setFont(font());
    p.setPen(palette().color(QPalette::PlaceholderText));
    if (m_labels) {
        // Steam's labels, each under its own fifth of the line. These stay put when anchors move.
        const QString names[] = {QStringLiteral("Negative"), QStringLiteral("Mixed"), QStringLiteral("Positive"), QStringLiteral("Very\nPositive"),
                                 QStringLiteral("Overwhelmingly\nPositive")};
        const int top = knobs + KnobRows * (KnobHeight + 2) + 2;
        for (int i = 0; i < 5; ++i)
            p.drawText(QRect(xOf(i / 5.0), top, line().width() / 5, height() - top), Qt::AlignHCenter | Qt::AlignTop, names[i]);
    } else if (!m_games.isEmpty()) {
        const QRect ends(0, line().top() - 4, width(), BandHeight + 8);
        p.drawText(ends, Qt::AlignLeft | Qt::AlignVCenter, Reviews::percentText(m_games.last().value));
        p.drawText(ends, Qt::AlignRight | Qt::AlignVCenter, Reviews::percentText(m_games.first().value));
    }
}

int RankScale::anchorNear(const QPoint &position) const
{
    if (position.y() < BarsTop)
        return -1;
    int best = -1;
    int distance = KnobWidth / 2 + 1;
    for (int i = 0; i < 4; ++i) {
        const int d = std::abs(position.x() - xOf(m_borders[i]));
        if (d < distance) {
            best = i;
            distance = d;
        }
    }
    return best;
}

void RankScale::moveActive(double relative)
{
    const double low = m_active < 3 ? m_borders[m_active + 1] : 0.0;
    const double high = m_active > 0 ? m_borders[m_active - 1] : 1.0;
    m_borders[m_active] = qBound(low, relative, high);
    update();
    emit changed();
}

void RankScale::mousePressEvent(QMouseEvent *event)
{
    const int anchor = event->button() == Qt::LeftButton ? anchorNear(event->position().toPoint()) : -1;
    if (anchor < 0)
        return;
    m_active = anchor;
    m_dragging = true;
    m_grabOffset = xOf(m_borders[anchor]) - int(event->position().x());
    update();
    emit changed();
}

void RankScale::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging) {
        const double to = (event->position().x() + m_grabOffset - line().left()) / line().width();
        // Several anchors on the same spot: the direction decides which one was meant.
        const double from = m_borders[m_active];
        while (to < from && m_active < 3 && m_borders[m_active + 1] == from)
            ++m_active;
        while (to > from && m_active > 0 && m_borders[m_active - 1] == from)
            --m_active;
        moveActive(to);
    } else if (anchorNear(event->position().toPoint()) >= 0)
        setCursor(Qt::SizeHorCursor);
    else
        unsetCursor();
}

void RankScale::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
}

void RankScale::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Left:
        moveActive(m_borders[m_active] - KeyStep);
        break;
    case Qt::Key_Right:
        moveActive(m_borders[m_active] + KeyStep);
        break;
    case Qt::Key_Up:
    case Qt::Key_Down:
        m_active = qBound(0, m_active + (event->key() == Qt::Key_Up ? -1 : 1), 3);
        update();
        emit changed();
        break;
    default:
        QWidget::keyPressEvent(event);
    }
}
