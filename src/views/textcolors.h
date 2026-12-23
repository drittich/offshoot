#pragma once

#include "repository/diff.h"
#include "views/worddiff.h"

#include <KSyntaxHighlighting/AbstractHighlighter>
#include <KSyntaxHighlighting/State>

#include <QColor>
#include <QHash>
#include <QObject>
#include <QTextBlock>
#include <QTextLayout>
#include <QTimer>

class QPalette;
class QTextDocument;

/**
 * Colours the text of a TextView: its syntax, and the words that changed within lines.
 *
 * It works through the text in short steps, so a long one doesn't block the UI.
 */
class TextColors : public QObject, private KSyntaxHighlighting::AbstractHighlighter
{
    Q_OBJECT
    Q_INTERFACES(KSyntaxHighlighting::AbstractHighlighter)

public:
    /// The colours behind lines that were added, for example, and behind the words that changed in them.
    struct Backgrounds {
        QColor line;
        QColor word;
    };

    explicit TextColors(QTextDocument *document);

    /**
     * Colours new text, of which block n is @p lines[n]. The first @p prefix characters of each line, such as
     * the + in a diff, aren't part of the file. The syntax follows from @p fileName.
     */
    void setText(const QList<DiffLine> &lines, int prefix, const QString &fileName);

    void setSyntaxShown(bool shown);
    void setChangedWordsShown(bool shown);
    /// Chooses the syntax colours that suit the palette and are legible on these backgrounds.
    void setColors(const QPalette &palette, const Backgrounds &added, const Backgrounds &removed);

private:
    void restart();
    void colorSome();
    void colorBlock(const QTextBlock &block);
    void colorSyntax(const QString &text, DiffLine::Kind kind);
    /// Finds which lines of the change starting at this one are versions of each other.
    void matchChange(const QTextBlock &first);
    void markWords(const QTextBlock &block, DiffLine::Kind kind);
    KSyntaxHighlighting::State highlight(const QString &text, const KSyntaxHighlighting::State &state);
    void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override;

    QTextDocument *m_document;
    QList<DiffLine> m_lines;
    int m_prefix = 0;
    QString m_fileName;
    bool m_isSyntaxShown = true;
    bool m_areWordsShown = true;
    QColor m_text;
    Backgrounds m_added;
    Backgrounds m_removed;

    QTimer m_timer;
    /// The next block to colour.
    QTextBlock m_next;
    /// What the lines so far mean for the next one, for each side of the diff.
    KSyntaxHighlighting::State m_oldState;
    KSyntaxHighlighting::State m_newState;
    /// The added line for each removed one, by line, for the change being coloured.
    QHash<int, int> m_matches;
    /// The changed words of its added lines, by line.
    QHash<int, QList<TextRange>> m_addedWords;
    /// The formats of the line being coloured.
    QList<QTextLayout::FormatRange> m_formats;
};
