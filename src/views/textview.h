#pragma once

#include "repository/diff.h"

#include <QPlainTextEdit>

class QHelpEvent;
class TextColors;

/// What to show beside some consecutive lines of a TextView.
struct LineNote {
    /// The first line, counted from 0.
    int line = 0;
    int lineCount = 0;
    /// One text for each column.
    QStringList columns;
    /// The same and more, for screen readers.
    QString description;
    QString toolTip;
};

/**
 * Shows a diff as read-only text, with the line numbers of both sides beside it. Can also show a whole file.
 *
 * The text is for reading: bytes that can't be displayed are replaced. In a diff, text block n shows
 * diff().lines[n], which gives the bytes behind it.
 */
class TextView : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit TextView(QWidget *parent = nullptr);

    /// Shows a diff, with syntax colours that suit @p fileName. With @p keepPlace, stays at the same line of the file.
    void setDiff(const FileDiff &diff, const QString &fileName, bool keepPlace = false);
    /// Shows a file's contents.
    void setContents(const QByteArray &contents, const QString &fileName);
    void clearText();
    /// Shows notes beside the text, which must be in order, until the text changes. Each has the same number of columns.
    void setNotes(const QList<LineNote> &notes);

    /// The diff shown. Empty while a whole file is shown.
    const FileDiff &diff() const;

    /// The added and removed lines of the diff in which something is selected, or without a selection the one the cursor
    /// is on. They are positions in diff().lines.
    QList<int> selectedChanges() const;
    /// The added and removed lines of the hunk that the cursor is in.
    QList<int> hunkChanges() const;
    /// Moves the cursor to a place that was right-clicked, unless it is in the selection.
    void moveCursorForMenu(const QPoint &globalPosition);

    void setSyntaxShown(bool shown);
    void setChangedWordsShown(bool shown);

    void goToNextChange();
    void goToPreviousChange();
    /// Goes to a line by its number in the new file, or in the old one if that is all there is. False if it isn't shown.
    bool goToLine(int number);
    /// The last line number shown on that side.
    int lastLine() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    class Gutter;

    void setLines(const QByteArray &bytes, const QList<DiffLine> &lines, const QString &fileName);
    void updateColors();
    void updateGutterWidth();
    /// Where the line shown as @p from, or if it is gone the next one, is in @p to.
    static int findSameLine(const QList<DiffLine> &from, int line, const QList<DiffLine> &to);
    /// The lines that start a change: the first of each run of added and removed ones.
    bool startsChange(int line) const;
    void goToChange(int line);
    /// The added and removed lines from one line to another.
    QList<int> changesBetween(int first, int last) const;
    void updateNoteWidths();
    /// The note on a line, or null.
    const LineNote *noteAt(int line) const;
    void showNoteToolTip(const QHelpEvent *event);
    void placeGutter();
    void updateTabWidth();
    void paintGutter(QPaintEvent *event);
    void paintNotes(QPainter *painter, const QRect &area) const;
    /// Paints the line colours behind the text or the numbers.
    void paintLineColors(QPainter *painter, const QRect &area) const;
    QColor lineColor(DiffLine::Kind kind) const;
    /// Tells screen readers about the current line, whose colour and numbers they can't see.
    void describeCurrentLine();

    FileDiff m_diff;
    /// What each text block shows. The same as m_diff.lines in a diff.
    QList<DiffLine> m_lines;
    QList<LineNote> m_notes;
    /// The width of each column of notes.
    QList<int> m_noteWidths;
    QWidget *m_gutter;
    TextColors *m_colors;
    /// Digits needed for each column of line numbers, or 0 for no column.
    int m_oldDigits = 1;
    int m_newDigits = 1;
};
