#include "ui/RankDialog.h"

#include "ui/CoverFlow.h"
#include "ui/ImageCache.h"
#include "ui_RankDialog.h"

#include <QCheckBox>
#include <QLocale>
#include <QPushButton>

RankDialog::RankDialog(const QList<Reviews::Scored> &games, const Reviews::Borders &borders, const QList<Reviews::Scored> &labelled,
                       bool useLabels, int withoutReviews, const QString &warning, ImageCache *images, QWidget *parent)
    : QDialog(parent)
    , m_ui(std::make_unique<Ui::RankDialog>())
    , m_modes{Mode{games, borders}, Mode{labelled, Reviews::LabelBorders}}
    , m_images(images)
{
    m_ui->setupUi(this);
    m_ui->steamLabelsCheck->setChecked(useLabels);
    QString count = games.size() == 1 ? QStringLiteral("1 game with reviews") : QStringLiteral("%1 games with reviews").arg(games.size());
    if (withoutReviews > 0)
        count += QStringLiteral(" · %1 without, which %2 to the tray").arg(withoutReviews).arg(withoutReviews == 1 ? QStringLiteral("goes") : QStringLiteral("go"));
    m_ui->countLabel->setText(count);
    m_ui->warningLabel->setText(warning);
    m_ui->warningLabel->setVisible(!warning.isEmpty());

    connect(m_ui->steamLabelsCheck, &QCheckBox::toggled, this, &RankDialog::showMode);
    connect(m_ui->scale, &RankScale::changed, this, [this] {
        mode().borders = m_ui->scale->borders();
        showBorder();
    });
    connect(m_images, &ImageCache::loaded, this, &RankDialog::showBorder);
    connect(m_ui->startOverButton, &QPushButton::clicked, this, [this] { m_ui->scale->setBorders(usesLabels() ? Reviews::LabelBorders : Reviews::SuggestedBorders); });
    connect(m_ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_ui->rankButton, &QPushButton::clicked, this, &QDialog::accept);
    showMode();
    m_ui->scale->setFocus();
}

RankDialog::~RankDialog() = default;

Reviews::Borders RankDialog::borders() const
{
    return m_modes[0].borders;
}

bool RankDialog::usesLabels() const
{
    return m_ui->steamLabelsCheck->isChecked();
}

QMap<QString, QStringList> RankDialog::tiers() const
{
    return Reviews::rank(mode().games, mode().borders);
}

void RankDialog::showMode()
{
    m_ui->scale->setGames(mode().games, usesLabels());
    m_ui->scale->setBorders(mode().borders);
}

void RankDialog::showBorder()
{
    const int border = m_ui->scale->active();
    const QString upper = Lists::Tiers[border];
    const QString lower = Lists::Tiers[border + 1];
    const Reviews::Scored *last = nullptr;
    const Reviews::Scored *first = nullptr;
    for (const auto &game : std::as_const(mode().games)) {
        const int tier = Reviews::tierIndex(game.relative, mode().borders);
        if (tier == border)
            last = &game;
        else if (tier == border + 1 && !first)
            first = &game;
    }
    m_ui->borderLabel->setText(QStringLiteral("The border between %1 and %2").arg(upper, lower));
    showGame(m_ui->lowerCover, m_ui->lowerLabel, QStringLiteral("Best in %1").arg(lower), first);
    showGame(m_ui->upperCover, m_ui->upperLabel, QStringLiteral("Last in %1").arg(upper), last);
}

void RankDialog::showGame(QLabel *cover, QLabel *text, const QString &where, const Reviews::Scored *game)
{
    cover->setFixedSize(CoverFlow::CoverSize);
    cover->setScaledContents(true);
    cover->setPixmap(game ? m_images->pixmap(game->game.imageUrl) : QPixmap());
    text->setTextFormat(Qt::PlainText);
    if (!game) {
        text->setText(where + QStringLiteral("\nno game"));
        return;
    }
    // A label depends on the number of reviews too. Rounded down, like the label's limits.
    const QString reviews = usesLabels() ? QStringLiteral("%1% of %2 reviews").arg(int(game->score.positive * 100 + 1e-6)).arg(QLocale().toString(game->score.count))
                                     : Reviews::percentText(game->value);
    text->setText(where + u'\n' + game->game.title + u'\n' + reviews);
}
