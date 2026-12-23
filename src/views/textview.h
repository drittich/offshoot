#pragma once

#include "repository/diff.h"

#include <QPlainTextEdit>

/**
 * Shows a diff as read-only text, with the line numbers of both sides beside it.
 *
 * The text is for reading: bytes that can't be displayed are replaced. Text block n shows
 * diff().lines[n], which gives the bytes behind it.
 */
class TextView : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit TextView(QWidget *parent = nullptr);

    void setDiff(const FileDiff &diff);
    const FileDiff &diff() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    class Gutter;

    void updateGutterWidth();
    void placeGutter();
    void paintGutter(QPaintEvent *event);
    /// Paints the line colours behind the text or the numbers.
    void paintLineColors(QPainter *painter, const QRect &area) const;
    QColor lineColor(DiffLine::Kind kind) const;
    /// Tells screen readers about the current line, whose colour and numbers they can't see.
    void describeCurrentLine();

    FileDiff m_diff;
    QWidget *m_gutter;
    /// Digits needed for each column of line numbers.
    int m_oldDigits = 1;
    int m_newDigits = 1;
};
