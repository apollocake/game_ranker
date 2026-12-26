#include "ui/DetailRow.h"

#include "core/GogClient.h"
#include "ui/CoverPainting.h"
#include "ui/PictureBox.h"

#include <QHBoxLayout>
#include <QLocale>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyle>
#include <QToolButton>

namespace {

QToolButton *arrowButton(const QString &name, Qt::ArrowType arrow, const QString &tip)
{
    auto *button = new QToolButton;
    button->setObjectName(name);
    button->setArrowType(arrow);
    button->setToolTip(tip);
    button->setAccessibleName(tip);
    button->setCursor(Qt::ArrowCursor);
    button->setFixedSize(34, 34);
    return button;
}

/// A column that's equally wide in every row, so the rows line up.
QLabel *column(const QString &name, const QString &widest, Qt::Alignment alignment)
{
    auto *label = new QLabel;
    label->setObjectName(name);
    label->setAlignment(alignment | Qt::AlignVCenter);
    label->ensurePolished(); // the stylesheet decides about the font
    label->setFixedWidth(label->fontMetrics().horizontalAdvance(widest) + 6);
    return label;
}

constexpr int MinTextWidth = 240;
constexpr int ScreenshotGap = 6;

} // namespace

ElidedLabel::ElidedLabel(const QString &name, QWidget *parent)
    : QLabel(parent)
{
    setObjectName(name);
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, width());
    style()->drawItemText(&p, rect(), int(Qt::AlignLeft | Qt::AlignVCenter), palette(), isEnabled(), shown, foregroundRole());
}

DetailRow::DetailRow(ImageCache *covers, ImageCache *screenshots, QWidget *parent)
    : QFrame(parent)
    , m_images(screenshots)
    , m_rank(column(QStringLiteral("rankLabel"), QStringLiteral("000"), Qt::AlignHCenter))
    , m_cover(new PictureBox(CoverSize, covers))
    , m_up(arrowButton(QStringLiteral("upButton"), Qt::UpArrow, QStringLiteral("Up one rank")))
    , m_down(arrowButton(QStringLiteral("downButton"), Qt::DownArrow, QStringLiteral("Down one rank")))
    , m_title(new QLabel)
    , m_facts(new ElidedLabel(QStringLiteral("factsLabel")))
    , m_genres(new ElidedLabel(QStringLiteral("genresLabel")))
    , m_reviews(new ElidedLabel(QStringLiteral("reviewsLabel")))
    , m_group(new ElidedLabel(QStringLiteral("groupLabel")))
    , m_strip(new QScrollArea)
{
    setCursor(Qt::OpenHandCursor);
    m_title->setObjectName(QStringLiteral("gameTitle"));
    m_title->setTextFormat(Qt::PlainText);
    m_title->setWordWrap(true);

    auto *ranking = new QVBoxLayout;
    ranking->setSpacing(6);
    ranking->addStretch();
    ranking->addWidget(m_up, 0, Qt::AlignHCenter);
    ranking->addWidget(m_rank, 0, Qt::AlignHCenter);
    ranking->addWidget(m_down, 0, Qt::AlignHCenter);
    ranking->addStretch();

    auto *text = new QWidget;
    text->setMinimumWidth(MinTextWidth);
    auto *lines = new QVBoxLayout(text);
    lines->setContentsMargins(0, 0, 0, 0);
    lines->setSpacing(8);
    lines->addStretch();
    for (QLabel *line : std::initializer_list<QLabel *>{m_title, m_facts, m_genres, m_reviews, m_group})
        lines->addWidget(line);
    lines->addStretch();

    m_strip->setObjectName(QStringLiteral("screenshotArea"));
    m_strip->setFrameShape(QFrame::NoFrame);
    m_strip->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_strip->setFixedHeight(qMax(CoverSize.height(), ScreenshotSize.height() + m_strip->horizontalScrollBar()->sizeHint().height()));
    m_strip->horizontalScrollBar()->setCursor(Qt::ArrowCursor);
    m_strip->horizontalScrollBar()->setSingleStep(60);
    m_strip->setWidget(new QWidget);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(14);
    layout->addLayout(ranking);
    layout->addWidget(m_cover);
    layout->addWidget(text, 2);
    layout->addWidget(m_strip, 5);

    connect(m_up, &QToolButton::clicked, this, [this] { emit moveRequested(-1); });
    connect(m_down, &QToolButton::clicked, this, [this] { emit moveRequested(1); });
}

void DetailRow::setContent(const Item &item, int rank, int ranks, const std::optional<GameDetails> &details)
{
    m_item = item;
    m_rank->setText(QString::number(rank));
    m_cover->setPicture(GogClient::largeImageUrl(item.imageUrl), item.title, item.isGroup());
    m_up->setEnabled(rank > 1);
    m_down->setEnabled(rank < ranks);
    m_title->setText(item.title);
    m_title->setToolTip(item.title);

    const auto d = details.value_or(GameDetails());
    const QString store = item.store == u"gog" ? QStringLiteral("GOG") : QStringLiteral("Steam");
    QStringList facts{store, d.year > 0 ? QString::number(d.year) : QString(), d.developer};
    facts.removeAll(QString());
    m_facts->setText(facts.join(QStringLiteral(" · ")));
    m_facts->setToolTip(d.developer);
    m_genres->setText(d.genres.join(QStringLiteral(", ")));
    m_genres->setToolTip(m_genres->text());
    m_reviews->setText(d.reviews ? QStringLiteral("%1 positive · %2 reviews").arg(Reviews::percentText(d.reviews->positive), QLocale().toString(d.reviews->count)) : QString());
    m_reviews->setToolTip(d.reviews ? QStringLiteral("Player reviews on %1").arg(store) : QString());

    QStringList others;
    for (const auto &game : item.group.mid(1))
        others.append(game.title);
    m_group->setText(QStringLiteral("With ") + others.join(QStringLiteral(", ")));
    m_group->setToolTip(others.join(u'\n'));
    m_group->setVisible(!others.isEmpty());

    if (m_urls == d.screenshots)
        return;
    m_urls = d.screenshots;
    // Placed by hand: until a layout gets to it, they'd all sit in view and start loading.
    auto *pictures = new QWidget;
    int x = 0;
    for (const auto &url : std::as_const(m_urls)) {
        auto *picture = new PictureBox(ScreenshotSize, m_images, pictures);
        picture->setPicture(url);
        picture->move(x, 0);
        x += ScreenshotSize.width() + ScreenshotGap;
    }
    pictures->resize(qMax(0, x - ScreenshotGap), ScreenshotSize.height());
    m_strip->setWidget(pictures); // deletes the old one
}

void DetailRow::setSelected(bool selected)
{
    if (std::exchange(m_selected, selected) != selected)
        update();
}

QWidgetList DetailRow::tabStops() const
{
    return {m_up, m_down, m_strip};
}

void DetailRow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(m_selected ? QPen(palette().color(QPalette::Highlight), 2) : QPen(Qt::NoPen));
    p.setBrush(palette().color(QPalette::Base));
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), CoverPainting::Radius, CoverPainting::Radius);
}
