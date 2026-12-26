#pragma once

#include <QWidget>

#include <memory>

class DetailList;
class ImageCache;
class QCheckBox;
class QLineEdit;

namespace Ui {
class DetailView;
}

/// One tier up close, in place of the whole board: a row per game instead of only covers.
/// Layout: DetailView.ui (edit in Qt Designer).
class DetailView : public QWidget
{
    Q_OBJECT
public:
    explicit DetailView(QWidget *parent = nullptr);
    ~DetailView() override;

    QString tier() const { return m_tier; }
    void setTier(const QString &tier);
    void setCounts(qsizetype shown, qsizetype all, qsizetype selected);

    DetailList *list() const;
    QLineEdit *searchEdit() const;
    QCheckBox *unplayedCheck() const;

signals:
    void backRequested();

private:
    std::unique_ptr<Ui::DetailView> m_ui;
    QString m_tier;
};
