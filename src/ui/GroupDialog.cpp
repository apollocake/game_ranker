#include "ui/GroupDialog.h"

#include "ui/CoverFlow.h"
#include "ui/ImageCache.h"
#include "ui_GroupDialog.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QRadioButton>
#include <QStyleOptionButton>
#include <QStylePainter>
#include <QToolButton>

namespace {

/// Shows keyboard focus on the round button only. KDE's Breeze style also underlines the label,
/// which here would draw a line across the cover.
class CoverRadioButton : public QRadioButton
{
public:
    using QRadioButton::QRadioButton;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStylePainter p(this);
        QStyleOptionButton option;
        initStyleOption(&option);
        option.rect = style()->subElementRect(QStyle::SE_RadioButtonIndicator, &option, this);
        p.drawPrimitive(QStyle::PE_IndicatorRadioButton, option);
        initStyleOption(&option);
        option.rect = style()->subElementRect(QStyle::SE_RadioButtonContents, &option, this);
        option.state &= ~QStyle::State_HasFocus;
        p.drawControl(QStyle::CE_RadioButtonLabel, option);
    }
};

} // namespace

GroupDialog::GroupDialog(const QList<Game> &games, const QString &main, const QString &title, ImageCache *images, QWidget *parent)
    : QDialog(parent)
    , m_ui(std::make_unique<Ui::GroupDialog>())
    , m_images(images)
{
    m_ui->setupUi(this);
    const bool editing = !title.isEmpty();
    setWindowTitle(editing ? QStringLiteral("Edit group") : QStringLiteral("New group"));
    m_ui->saveButton->setText(editing ? QStringLiteral("Save") : QStringLiteral("Create group"));
    m_ui->ungroupButton->setVisible(editing);

    for (const auto &game : games)
        addRow(game, game.id == main);
    m_ownTitle = editing && title != mainGame().title;
    if (m_ownTitle)
        m_ui->titleEdit->setText(title);
    mainChanged();
    m_ui->titleEdit->selectAll();

    connect(m_ui->titleEdit, &QLineEdit::textEdited, this, [this](const QString &text) { m_ownTitle = !text.trimmed().isEmpty(); });
    connect(m_ui->saveButton, &QPushButton::clicked, this, &QDialog::accept);
    connect(m_ui->cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_ui->ungroupButton, &QPushButton::clicked, this, [this] {
        m_outcome = Ungroup;
        accept();
    });
    connect(m_images, &ImageCache::loaded, this, &GroupDialog::showCovers);
    showCovers();
}

GroupDialog::~GroupDialog() = default;

void GroupDialog::addRow(const Game &game, bool isMain)
{
    auto *widget = new QWidget;
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);

    QString label = game.title;
    auto *choose = new CoverRadioButton(QStringLiteral("  ") + label.replace(u'&', QStringLiteral("&&")));
    choose->setIconSize(CoverFlow::CoverSize);
    choose->setAutoExclusive(false); // they're in separate rows, so that has to be done by hand
    choose->setChecked(isMain);
    layout->addWidget(choose, 1);

    auto *remove = new QToolButton;
    remove->setText(QStringLiteral("✕"));
    remove->setAutoRaise(true);
    remove->setToolTip(QStringLiteral("Leave this game out of the group"));
    layout->addWidget(remove);

    m_ui->gamesLayout->insertWidget(int(m_rows.size()), widget);
    m_rows.append({game, widget, choose, remove});
    connect(choose, &QRadioButton::clicked, this, [this, choose] {
        for (const auto &row : std::as_const(m_rows))
            row.choose->setChecked(row.choose == choose);
        mainChanged();
    });
    connect(remove, &QToolButton::clicked, this, [this, id = game.id] { removeRow(id); });
}

void GroupDialog::removeRow(const QString &id)
{
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [&](const Row &r) { return r.game.id == id; });
    const bool wasMain = row->choose->isChecked();
    row->widget->hide();
    row->widget->deleteLater();
    m_rows.erase(row);
    if (wasMain)
        m_rows.first().choose->setChecked(true);
    mainChanged();
}

void GroupDialog::mainChanged()
{
    for (const auto &row : std::as_const(m_rows))
        row.remove->setEnabled(m_rows.size() > 2); // a group needs two
    m_ui->titleEdit->setPlaceholderText(mainGame().title);
    if (!m_ownTitle)
        m_ui->titleEdit->setText(mainGame().title);
}

void GroupDialog::showCovers()
{
    for (const auto &row : std::as_const(m_rows)) {
        if (const auto cover = m_images->pixmap(row.game.imageUrl); !cover.isNull())
            row.choose->setIcon(cover);
    }
}

const Game &GroupDialog::mainGame() const
{
    const auto row = std::find_if(m_rows.begin(), m_rows.end(), [](const Row &r) { return r.choose->isChecked(); });
    return row == m_rows.end() ? m_rows.first().game : row->game;
}

QStringList GroupDialog::games() const
{
    QStringList ids{mainGame().id};
    for (const auto &row : m_rows) {
        if (row.game.id != ids.first())
            ids.append(row.game.id);
    }
    return ids;
}

QString GroupDialog::title() const
{
    const QString text = m_ui->titleEdit->text().trimmed();
    return text.isEmpty() ? mainGame().title : text;
}
