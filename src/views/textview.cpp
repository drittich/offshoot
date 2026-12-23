#include "views/textview.h"

#include <KLocalizedString>

#include <QFontDatabase>
#include <QPaintEvent>
#include <QPainter>
#include <QTextBlock>

#include <algorithm>
#include <functional>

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

private:
    TextView *m_view;
};

namespace
{
/// The space beside each column of numbers.
constexpr int gutterPadding = 6;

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
bool hasMixedLineEndings(const FileDiff &diff)
{
    bool withReturn = false;
    bool withoutReturn = false;
    for (qsizetype i = 0; i < diff.lines.size(); ++i) {
        const bool hasNewline = i + 1 == diff.lines.size() || diff.lines[i + 1].kind != DiffLine::Kind::NoNewline;
        if (isContent(diff.lines[i].kind) && hasNewline) {
            (diff.lineBytes(diff.lines[i]).endsWith('\r') ? withReturn : withoutReturn) = true;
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
{
    setAccessibleName(i18n("Changes in the file"));
    setReadOnly(true);
    // The keyboard can then select text too, and screen readers can go through the lines.
    setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    setLineWrapMode(NoWrap);
    setFrameShape(NoFrame);
    setLayoutDirection(Qt::LeftToRight);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setTabStopDistance(4 * fontMetrics().horizontalAdvance(QLatin1Char(' ')));

    connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &area, int scrolledBy) {
        if (scrolledBy) {
            m_gutter->scroll(0, scrolledBy);
        } else {
            m_gutter->update(0, area.y(), m_gutter->width(), area.height());
        }
    });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, &TextView::describeCurrentLine);
}

void TextView::setDiff(const FileDiff &diff)
{
    const bool hideReturns = !hasMixedLineEndings(diff);
    QString text;
    text.reserve(diff.patch.size());
    for (const DiffLine &line : diff.lines) {
        if (line.start > 0) {
            text += QLatin1Char('\n');
        }
        text += displayText(diff.lineBytes(line), hideReturns);
    }
    m_diff = diff;
    setPlainText(text);
    updateGutterWidth();
    describeCurrentLine();
}

const FileDiff &TextView::diff() const
{
    return m_diff;
}

void TextView::updateGutterWidth()
{
    m_oldDigits = digits(m_diff.lines, &DiffLine::oldNumber);
    m_newDigits = digits(m_diff.lines, &DiffLine::newNumber);
    const int digitWidth = fontMetrics().horizontalAdvance(QLatin1Char('0'));
    setViewportMargins((m_oldDigits + m_newDigits) * digitWidth + 4 * gutterPadding, 0, 0, 0);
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

QColor TextView::lineColor(DiffLine::Kind kind) const
{
    const QColor base = palette().color(QPalette::Base);
    switch (kind) {
    case DiffLine::Kind::Added:
        return mix(base, QColor(0x00, 0xb0, 0x30), 0.22F);
    case DiffLine::Kind::Removed:
        return mix(base, QColor(0xf0, 0x20, 0x20), 0.22F);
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
    for (QTextBlock block = firstVisibleBlock(); block.isValid() && block.blockNumber() < m_diff.lines.size(); block = block.next()) {
        const QRectF line = blockBoundingGeometry(block).translated(contentOffset());
        if (line.top() > area.bottom()) {
            break;
        }
        if (const QColor color = lineColor(m_diff.lines[block.blockNumber()].kind); color.isValid()) {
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
    const int digitWidth = fontMetrics().horizontalAdvance(QLatin1Char('0'));
    const int oldRight = gutterPadding + m_oldDigits * digitWidth;
    const int newRight = oldRight + 2 * gutterPadding + m_newDigits * digitWidth;
    for (QTextBlock block = firstVisibleBlock(); block.isValid() && block.blockNumber() < m_diff.lines.size(); block = block.next()) {
        const QRectF position = blockBoundingGeometry(block).translated(contentOffset());
        if (position.top() > event->rect().bottom()) {
            break;
        }
        const DiffLine &line = m_diff.lines[block.blockNumber()];
        const auto drawNumber = [&](int number, int right) {
            if (number > 0) {
                painter.drawText(QRectF(0, position.top(), right, position.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(number));
            }
        };
        drawNumber(line.oldNumber, oldRight);
        drawNumber(line.newNumber, newRight);
    }
}

void TextView::describeCurrentLine()
{
    const DiffLine line = m_diff.lines.value(textCursor().blockNumber());
    QString description;
    if (line.kind == DiffLine::Kind::Added) {
        description = i18n("added, new line %1", QString::number(line.newNumber));
    } else if (line.kind == DiffLine::Kind::Removed) {
        description = i18n("removed, old line %1", QString::number(line.oldNumber));
    } else if (line.kind == DiffLine::Kind::Context) {
        description = i18n("old line %1, new line %2", QString::number(line.oldNumber), QString::number(line.newNumber));
    }
    if (description != accessibleDescription()) {
        setAccessibleDescription(description);
    }
}
