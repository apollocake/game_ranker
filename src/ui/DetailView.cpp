#include "ui/DetailView.h"

#include "ui/DetailList.h"
#include "ui_DetailView.h"

#include <QScrollBar>
#include <QStyle>

DetailView::DetailView(QWidget *parent)
    : QWidget(parent)
    , m_ui(std::make_unique<Ui::DetailView>())
{
    m_ui->setupUi(this);
    m_ui->emptyLabel->hide();
    m_ui->listArea->verticalScrollBar()->setSingleStep(40); // the rows are tall
    connect(m_ui->backButton, &QPushButton::clicked, this, &DetailView::backRequested);
}

DetailView::~DetailView() = default;

void DetailView::setTier(const QString &tier)
{
    m_tier = tier;
    m_ui->tierLabel->setText(tier);
    m_ui->tierLabel->setProperty("tier", tier); // picks the color in the stylesheet, which needs a fresh look at it
    m_ui->tierLabel->style()->unpolish(m_ui->tierLabel);
    m_ui->tierLabel->style()->polish(m_ui->tierLabel);
    m_ui->listArea->verticalScrollBar()->setValue(0);
}

void DetailView::setCounts(qsizetype shown, qsizetype all, qsizetype selected)
{
    QString text = all == 1 ? QStringLiteral("1 game") : QStringLiteral("%1 games").arg(all);
    if (shown != all)
        text = QStringLiteral("%1 of %2").arg(shown).arg(text);
    if (selected > 0)
        text.prepend(QStringLiteral("%1 selected · ").arg(selected));
    m_ui->countLabel->setText(text);
    m_ui->emptyLabel->setText(all == 0 ? QStringLiteral("Nothing is ranked in %1 yet.").arg(m_tier) : QStringLiteral("No game in %1 matches.").arg(m_tier));
    m_ui->emptyLabel->setVisible(shown == 0);
    m_ui->listArea->setVisible(shown > 0);
}

DetailList *DetailView::list() const
{
    return m_ui->list;
}

QLineEdit *DetailView::searchEdit() const
{
    return m_ui->searchEdit;
}

QCheckBox *DetailView::unplayedCheck() const
{
    return m_ui->unplayedCheck;
}
