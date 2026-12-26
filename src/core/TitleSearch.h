#pragma once

#include <QString>
#include <QStringList>

#include <algorithm>

/// Matches game titles against typed text: every word must appear somewhere in the title. Case,
/// accents and punctuation don't matter, so "meiers civ" finds "Sid Meier's Civilization".
class TitleSearch
{
public:
    explicit TitleSearch(const QString &text)
        : m_words(simplify(text).split(u' ', Qt::SkipEmptyParts))
    {
    }

    bool isEmpty() const { return m_words.isEmpty(); } ///< Matches everything.

    bool matches(const QString &title) const
    {
        const QString simple = simplify(title);
        return std::all_of(m_words.begin(), m_words.end(), [&](const QString &word) { return simple.contains(word); });
    }

private:
    static QString simplify(const QString &text)
    {
        QString out;
        for (const QChar c : text.normalized(QString::NormalizationForm_D)) { // splits accents off their letters
            if (c.isLetterOrNumber())
                out += c.toCaseFolded();
            else if (c.isSpace() || c == u'-' || c == u':' || c == u'/')
                out += u' ';
        }
        return out;
    }

    QStringList m_words;
};
