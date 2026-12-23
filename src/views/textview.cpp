#include "views/textview.h"

#include "views/fixedfont.h"
#include "views/textcolors.h"

#include <KLocalizedString>

#include <QEvent>
#include <QHelpEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QTextBlock>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <functional>
#include <utility>

/// The strip on the left with the line numbers.
class TextView::Gutter : public QWidget
{
public:
    explicit Gutter(TextView *view)
        : QWidget(view)
        , m_view(view)
    {
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        m_view->paintGutter(event);
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip) {
            m_view->showNoteToolTip(static_cast<QHelpEvent *>(event));
            return true;
        }
        return QWidget::event(event);
    }

private:
    TextView *m_view;
};

namespace
{
/// The space beside each column of numbers.
constexpr int gutterPadding = 6;

constexpr QColor addedColor(0x00, 0xb0, 0x30);
constexpr QColor removedColor(0xf0, 0x20, 0x20);

QColor mix(const QColor &base, const QColor &color, float amount)
{
    return QColor::fromRgbF(base.redF() + (color.redF() - base.redF()) * amount,
                            base.greenF() + (color.greenF() - base.greenF()) * amount,
                            base.blueF() + (color.blueF() - base.blueF()) * amount);
}

/// A line for display. Characters that QTextDocument would break the line at, or drop, get a visible stand-in.
QString displayText(QByteArrayView bytes, bool hideFinalReturn)
{
    if (hideFinalReturn && bytes.endsWith('\r')) {
        bytes.chop(1);
    }
    QString text = QString::fromUtf8(bytes);
    for (QChar &character : text) {
        const char16_t code = character.unicode();
        if (code < 0x20 && code != u'\t') {
            character = QChar(0x2400 + code); // The Unicode pictures of control characters.
        } else if (code == 0x2028 || code == 0x2029 || code == 0xfdd0 || code == 0xfdd1) {
            character = QChar::ReplacementCharacter;
        }
    }
    return text;
}

bool isContent(DiffLine::Kind kind)
{
    return kind == DiffLine::Kind::Context || kind == DiffLine::Kind::Added || kind == DiffLine::Kind::Removed;
}

/// Whether some lines end in CR LF and others in LF alone. Only then is the difference worth showing.
bool hasMixedLineEndings(const QByteArray &bytes, const QList<DiffLine> &lines)
{
    bool withReturn = false;
    bool withoutReturn = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const DiffLine &line = lines[i];
        const bool hasNewline = line.start + line.size < bytes.size() && (i + 1 == lines.size() || lines[i + 1].kind != DiffLine::Kind::NoNewline);
        if (isContent(line.kind) && hasNewline) {
            (QByteArrayView(bytes).sliced(line.start, line.size).endsWith('\r') ? withReturn : withoutReturn) = true;
        }
    }
    return withReturn && withoutReturn;
}

int digits(const QList<DiffLine> &lines, int DiffLine::*number)
{
    const auto largest = std::ranges::max_element(lines, {}, number);
    return largest == lines.end() ? 1 : int(QString::number(std::invoke(number, *largest)).size());
}
}

TextView::TextView(QWidget *parent)
    : QPlainTextEdit(parent)
    , m_gutter(new Gutter(this))
    , m_colors(new TextColors(document()))
{
    setAccessibleName(i18n("Changes in the file"));
    setReadOnly(true);
    // The keyboard can then select text too, and screen readers can go through the lines.
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    setLineWrapMode(NoWrap);
    setFrameShape(NoFrame);
    setLayoutDirection(Qt::LeftToRight);
    useFixedFont(this);
    updateTabWidth();

    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &area, int scrolledBy) {
        if (scrolledBy && m_notes.isEmpty()) {
            m_gutter->scroll(0, scrolledBy);
        } else if (scrolledBy) {
            m_gutter->update(); // The note at the top moves with the view.
        } else {
            m_gutter->update(0, area.y(), m_gutter->width(), area.height());
        }
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &TextView::describeCurrentLine);
    updateColors();
}

void TextView::setDiff(const FileDiff &diff, const QString &fileName, bool keepPlace)
{
    const QList<DiffLine> previous = m_lines;
    const int cursor = textCursor().blockNumber();
    const int top = firstVisibleBlock().blockNumber();
    const bool isCursorVisible = viewport()->rect().intersects(cursorRect());

    m_diff = diff;
    setLines(diff.patch, diff.lines, fileName);

    if (keepPlace && !previous.isEmpty() && !m_lines.isEmpty()) {
        const int line = findSameLine(previous, cursor, m_lines);
        setTextCursor(QTextCursor(document()->findBlockByNumber(line)));
        verticalScrollBar()->setValue(isCursorVisible ? line - (cursor - top) : findSameLine(previous, top, m_lines));
    }
}

void TextView::setContents(const QByteArray &contents, const QString &fileName)
{
    QList<DiffLine> lines;
    for (qsizetype start = 0; start < contents.size();) {
        const qsizetype newline = contents.indexOf('\n', start);
        const qsizetype end = newline < 0 ? contents.size() : newline;
        lines.append({.kind = DiffLine::Kind::Context, .start = start, .size = end - start, .oldNumber = 0, .newNumber = int(lines.size()) + 1});
        start = end + 1;
    }
    m_diff = {};
    setLines(contents, lines, fileName);
}

void TextView::clearText()
{
    m_diff = {};
    setLines({}, {}, {});
}

void TextView::setLines(const QByteArray &bytes, const QList<DiffLine> &lines, const QString &fileName)
{
    const bool hideReturns = !hasMixedLineEndings(bytes, lines);
    QString text;
    text.reserve(bytes.size());
    for (const DiffLine &line : lines) {
        if (line.start > 0) {
            text += QLatin1Char('\n');
        }
        text += displayText(QByteArrayView(bytes).sliced(line.start, line.size), hideReturns);
    }
    // The old lines no longer describe the text while it is being replaced.
    m_lines.clear();
    m_notes.clear();
    updateNoteWidths();
    m_colors->setText({}, 0, fileName);
    setPlainText(text);
    m_lines = lines;
    m_colors->setText(lines, m_diff.lines.isEmpty() ? 0 : 1, fileName);
    updateGutterWidth();
    describeCurrentLine();
}

void TextView::setNotes(const QList<LineNote> &notes)
{
    m_notes = notes;
    updateNoteWidths();
    updateGutterWidth();
    m_gutter->update();
    describeCurrentLine();
}

const LineNote *TextView::noteAt(int line) const
{
    const auto after = std::ranges::upper_bound(m_notes, line, {}, &LineNote::line);
    if (after == m_notes.begin()) {
        return nullptr;
    }
    const LineNote &note = *std::prev(after);
    return line < note.line + note.lineCount ? &note : nullptr;
}

void TextView::updateNoteWidths()
{
    m_noteWidths.clear();
    // A long name must not take the place of the text.
    const QFontMetricsF metrics(font());
    const qreal widest = 24 * metrics.averageCharWidth();
    QSet<std::pair<qsizetype, QString>> measured;
    for (const LineNote &note : std::as_const(m_notes)) {
        m_noteWidths.resize(std::max(m_noteWidths.size(), note.columns.size()));
        for (qsizetype column = 0; column < note.columns.size(); ++column) {
            const QString &text = note.columns[column];
            if (!measured.contains({column, text})) {
                measured.insert({column, text});
                // One more, so that rounding doesn't cut anything off.
                m_noteWidths[column] = std::max(m_noteWidths[column], qCeil(std::min(widest, metrics.horizontalAdvance(text))) + 1);
            }
        }
    }
}

void TextView::showNoteToolTip(const QHelpEvent *event)
{
    const int y = viewport()->mapFromGlobal(event->globalPos()).y();
    const QTextBlock block = cursorForPosition(QPoint(0, y)).block();
    const QRectF area = blockBoundingGeometry(block).translated(contentOffset());
    const LineNote *note = y >= area.top() && y < area.bottom() ? noteAt(block.blockNumber()) : nullptr;
    QToolTip::showText(event->globalPos(), note ? note->toolTip : QString(), this);
}

bool TextView::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::ToolTip && !m_notes.isEmpty()) {
        showNoteToolTip(static_cast<QHelpEvent *>(event));
        return true;
    }
    return QPlainTextEdit::viewportEvent(event);
}

void TextView::setSyntaxShown(bool shown)
{
    m_colors->setSyntaxShown(shown);
}

void TextView::setChangedWordsShown(bool shown)
{
    m_colors->setChangedWordsShown(shown);
}

int TextView::findSameLine(const QList<DiffLine> &from, int line, const QList<DiffLine> &to)
{
    const auto firstHunk = std::ranges::find(from, DiffLine::Kind::Hunk, &DiffLine::kind);
    if (line < firstHunk - from.begin()) {
        return std::min(line, int(to.size()) - 1); // The header is always the same.
    }
    // A hunk's heading has no numbers, so take the line below it.
    const auto start = std::find_if(from.begin() + line, from.end(), [](const DiffLine &candidate) { return isContent(candidate.kind); });
    if (start == from.end()) {
        return int(to.size()) - 1;
    }
    const auto number = start->kind == DiffLine::Kind::Removed ? &DiffLine::oldNumber : &DiffLine::newNumber;
    const auto same = std::ranges::find_if(to, [&](const DiffLine &candidate) { return std::invoke(number, candidate) >= std::invoke(number, *start); });
    return same == to.end() ? int(to.size()) - 1 : int(same - to.begin());
}

bool TextView::startsChange(int line) const
{
    const auto isChange = [this](int candidate) {
        const DiffLine::Kind kind = m_lines.value(candidate).kind;
        return kind == DiffLine::Kind::Added || kind == DiffLine::Kind::Removed || kind == DiffLine::Kind::NoNewline;
    };
    return isChange(line) && !isChange(line - 1) && m_lines[line].kind != DiffLine::Kind::NoNewline;
}

void TextView::goToNextChange()
{
    for (int line = textCursor().blockNumber() + 1; line < m_lines.size(); ++line) {
        if (startsChange(line)) {
            goToChange(line);
            return;
        }
    }
}

void TextView::goToPreviousChange()
{
    for (int line = std::min(textCursor().blockNumber(), int(m_lines.size())) - 1; line >= 0; --line) {
        if (startsChange(line)) {
            goToChange(line);
            return;
        }
    }
}

void TextView::goToChange(int line)
{
    setTextCursor(QTextCursor(document()->findBlockByNumber(line)));
    // At the edge of the view, only the change's first line would show.
    if (cursorRect().bottom() > viewport()->height() * 2 / 3 || cursorRect().top() < viewport()->height() / 10) {
        centerCursor();
    }
}

bool TextView::goToLine(int number)
{
    const auto side = std::ranges::any_of(m_lines, [](const DiffLine &line) { return line.newNumber > 0; }) ? &DiffLine::newNumber : &DiffLine::oldNumber;
    const auto line = std::ranges::find(m_lines, number, side);
    if (number < 1 || line == m_lines.end()) {
        return false;
    }
    setTextCursor(QTextCursor(document()->findBlockByNumber(int(line - m_lines.begin()))));
    centerCursor();
    return true;
}

int TextView::lastLine() const
{
    int last = 0;
    for (const DiffLine &line : m_lines) {
        last = std::max(last, line.newNumber);
    }
    if (last == 0) {
        for (const DiffLine &line : m_lines) {
            last = std::max(last, line.oldNumber);
        }
    }
    return last;
}

const FileDiff &TextView::diff() const
{
    return m_diff;
}

QList<int> TextView::changesBetween(int first, int last) const
{
    QList<int> changes;
    // While the text is being replaced, there are no lines.
    for (int line = first; line <= last && line < m_lines.size(); ++line) {
        if (m_lines[line].kind == DiffLine::Kind::Added || m_lines[line].kind == DiffLine::Kind::Removed) {
            changes.append(line);
        }
    }
    return changes;
}

QList<int> TextView::selectedChanges() const
{
    const QTextCursor cursor = textCursor();
    if (!cursor.hasSelection()) {
        return changesBetween(cursor.blockNumber(), cursor.blockNumber());
    }
    // A line counts if one of its characters is selected, so not if the selection only reaches its edge.
    const QTextBlock first = document()->findBlock(cursor.selectionStart());
    const QTextBlock last = document()->findBlock(cursor.selectionEnd());
    const bool skipsFirst = cursor.selectionStart() == first.position() + first.length() - 1;
    const bool skipsLast = cursor.selectionEnd() == last.position();
    return changesBetween(first.blockNumber() + skipsFirst, last.blockNumber() - skipsLast);
}

QList<int> TextView::hunkChanges() const
{
    const auto isHunk = [this](int line) { return m_lines[line].kind == DiffLine::Kind::Hunk; };
    int first = std::min(textCursor().blockNumber(), int(m_lines.size()) - 1);
    while (first >= 0 && !isHunk(first)) {
        --first;
    }
    if (first < 0) {
        return {};
    }
    int last = first;
    while (last + 1 < m_lines.size() && !isHunk(last + 1)) {
        ++last;
    }
    return changesBetween(first, last);
}

void TextView::moveCursorForMenu(const QPoint &globalPosition)
{
    QPoint position = viewport()->mapFromGlobal(globalPosition);
    position.setX(std::max(position.x(), 0)); // The numbers and notes belong to their line.
    const QTextCursor clicked = cursorForPosition(position);
    const QTextCursor current = textCursor();
    const bool isInSelection = current.hasSelection() && clicked.position() >= current.selectionStart() && clicked.position() <= current.selectionEnd();
    if (viewport()->rect().contains(position) && !isInSelection) {
        setTextCursor(clicked);
    }
}

void TextView::updateGutterWidth()
{
    // A whole file has only one side.
    m_oldDigits = m_diff.lines.isEmpty() ? 0 : digits(m_lines, &DiffLine::oldNumber);
    m_newDigits = digits(m_lines, &DiffLine::newNumber);
    const int digitWidth = fontMetrics().horizontalAdvance(QLatin1Char('0'));
    int notesWidth = 0;
    for (const int width : std::as_const(m_noteWidths)) {
        notesWidth += width + 2 * gutterPadding;
    }
    setViewportMargins(notesWidth + (m_oldDigits + m_newDigits) * digitWidth + (m_oldDigits > 0 ? 4 : 2) * gutterPadding, 0, 0, 0);
    placeGutter();
}

void TextView::placeGutter()
{
    const QRect area = contentsRect();
    m_gutter->setGeometry(area.left(), area.top(), viewportMargins().left(), viewport()->height());
}

void TextView::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    placeGutter();
}

void TextView::changeEvent(QEvent *event)
{
    QPlainTextEdit::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        updateColors();
    } else if (event->type() == QEvent::FontChange) {
        updateTabWidth();
        updateNoteWidths();
        updateGutterWidth();
    }
}

void TextView::updateTabWidth()
{
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(QLatin1Char(' ')));
}

void TextView::updateColors()
{
    const QColor base = palette().color(QPalette::Base);
    m_colors->setColors(palette(),
                        {.line = lineColor(DiffLine::Kind::Added), .word = mix(base, addedColor, 0.5F)},
                        {.line = lineColor(DiffLine::Kind::Removed), .word = mix(base, removedColor, 0.5F)});
}

QColor TextView::lineColor(DiffLine::Kind kind) const
{
    const QColor base = palette().color(QPalette::Base);
    switch (kind) {
    case DiffLine::Kind::Added:
        return mix(base, addedColor, 0.22F);
    case DiffLine::Kind::Removed:
        return mix(base, removedColor, 0.22F);
    case DiffLine::Kind::Hunk:
        return mix(base, palette().color(QPalette::Text), 0.12F);
    case DiffLine::Kind::Header:
    case DiffLine::Kind::Context:
    case DiffLine::Kind::NoNewline:
        break;
    }
    return {};
}

void TextView::paintLineColors(QPainter *painter, const QRect &area) const
{
    for (QTextBlock block = firstVisibleBlock(); block.isValid() && block.blockNumber() < m_lines.size(); block = block.next()) {
        const QRectF line = blockBoundingGeometry(block).translated(contentOffset());
        if (line.top() > area.bottom()) {
            break;
        }
        if (const QColor color = lineColor(m_lines[block.blockNumber()].kind); color.isValid()) {
            painter->fillRect(QRectF(area.left(), line.top(), area.width(), line.height()), color);
        }
    }
}

void TextView::paintEvent(QPaintEvent *event)
{
    {
        QPainter painter(viewport());
        paintLineColors(&painter, event->rect());
    }
    QPlainTextEdit::paintEvent(event);
}

void TextView::paintGutter(QPaintEvent *event)
{
    QPainter painter(m_gutter);
    painter.fillRect(event->rect(), palette().color(QPalette::Base));
    paintLineColors(&painter, event->rect());

    painter.setFont(font());
    painter.setPen(palette().color(QPalette::PlaceholderText));
    paintNotes(&painter, event->rect());
    for (const int width : std::as_const(m_noteWidths)) {
        painter.translate(width + 2 * gutterPadding, 0);
    }
    const int digitWidth = fontMetrics().horizontalAdvance(QLatin1Char('0'));
    const int oldRight = gutterPadding + m_oldDigits * digitWidth;
    const int newRight = (m_oldDigits > 0 ? oldRight + 2 * gutterPadding : gutterPadding) + m_newDigits * digitWidth;
    for (QTextBlock block = firstVisibleBlock(); block.isValid() && block.blockNumber() < m_lines.size(); block = block.next()) {
        const QRectF position = blockBoundingGeometry(block).translated(contentOffset());
        if (position.top() > event->rect().bottom()) {
            break;
        }
        const DiffLine &line = m_lines[block.blockNumber()];
        const auto drawNumber = [&](int number, int right) {
            if (number > 0) {
                painter.drawText(QRectF(0, position.top(), right, position.height()), Qt::AlignRight | Qt::AlignTop, QString::number(number));
            }
        };
        drawNumber(line.oldNumber, oldRight);
        drawNumber(line.newNumber, newRight);
    }
}

void TextView::paintNotes(QPainter *painter, const QRect &area) const
{
    const QColor border = mix(palette().color(QPalette::Base), palette().color(QPalette::Text), 0.2F);
    const QTextBlock top = firstVisibleBlock();
    for (QTextBlock block = top; block.isValid(); block = block.next()) {
        const QRectF position = blockBoundingGeometry(block).translated(contentOffset());
        if (position.top() > area.bottom()) {
            break;
        }
        const LineNote *note = noteAt(block.blockNumber());
        // At the top of the view, the note of a line above it still applies.
        if (!note || (note->line != block.blockNumber() && block != top)) {
            continue;
        }
        if (note->line == block.blockNumber() && note->line > 0) {
            painter->fillRect(QRectF(0, position.top(), m_gutter->width(), 1), border);
        }
        qreal left = gutterPadding;
        for (qsizetype column = 0; column < note->columns.size(); ++column) {
            const QString text = fontMetrics().elidedText(note->columns[column], Qt::ElideRight, m_noteWidths[column]);
            painter->drawText(QRectF(left, position.top(), m_noteWidths[column], position.height()), Qt::AlignLeft | Qt::AlignTop, text);
            left += m_noteWidths[column] + 2 * gutterPadding;
        }
    }
}

void TextView::describeCurrentLine()
{
    const DiffLine line = m_lines.value(textCursor().blockNumber());
    QString description;
    if (line.kind == DiffLine::Kind::Added) {
        description = i18n("added, new line %1", QString::number(line.newNumber));
    } else if (line.kind == DiffLine::Kind::Removed) {
        description = i18n("removed, old line %1", QString::number(line.oldNumber));
    } else if (line.kind == DiffLine::Kind::Context && line.oldNumber == 0) {
        description = i18n("line %1", QString::number(line.newNumber));
    } else if (line.kind == DiffLine::Kind::Context) {
        description = i18n("old line %1, new line %2", QString::number(line.oldNumber), QString::number(line.newNumber));
    }
    if (const LineNote *note = noteAt(textCursor().blockNumber())) {
        description += QStringLiteral(", ") + note->description;
    }
    if (description != accessibleDescription()) {
        setAccessibleDescription(description);
    }
}
