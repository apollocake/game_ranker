#pragma once

#include <QObject>
#include <QSet>
#include <QString>

/// The games picked with a click, Ctrl+click or a selection box, shared by all the cover flows so that a selection can span
/// them, and the games being dragged right now.
class Selection : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    const QSet<QString> &ids() const { return m_ids; }
    bool contains(const QString &id) const { return m_ids.contains(id); }

    void toggle(const QString &id)
    {
        if (!m_ids.remove(id))
            m_ids.insert(id);
        emit changed();
    }
    void selectOnly(const QString &id) { select({id}); }
    void select(const QSet<QString> &ids)
    {
        if (m_ids == ids)
            return;
        m_ids = ids;
        emit changed();
    }
    void clear() { keepOnly({}); }
    void keepOnly(const QSet<QString> &ids)
    {
        const auto before = m_ids.size();
        m_ids.intersect(ids);
        if (m_ids.size() != before)
            emit changed();
    }

    bool isDragged(const QString &id) const { return m_dragged.contains(id); }
    void setDragged(const QSet<QString> &ids)
    {
        m_dragged = ids;
        emit changed();
    }

signals:
    void changed();

private:
    QSet<QString> m_ids;
    QSet<QString> m_dragged;
};
