#include "views/textcolors.h"

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/Theme>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPalette>
#include <QTextDocument>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
/// How long to work before letting the UI handle events.
constexpr int stepMilliseconds = 10;
/// Lines over this many characters, as in minified code, would take too long.
constexpr qsizetype longestLine = 10'000;

/// The known languages and themes. Reading them takes a moment, so all views share them.
KSyntaxHighlighting::Repository *languages()
{
    static auto *const repository = [] {
        auto *created = new KSyntaxHighlighting::Repository;
        created->setParent(QCoreApplication::instance());
        return created;
    }();
    return repository;
}

/// The contrast between two colours, from 1 to 21, as the Web Content Accessibility Guidelines define it.
double contrast(const QColor &one, const QColor &other)
{
    const auto luminance = [](const QColor &color) {
        const auto linear = [](double value) {
            return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    };
    const auto [darker, lighter] = std::minmax({luminance(one), luminance(other)});
    return (lighter + 0.05) / (darker + 0.05);
}

/// Moves a syntax colour towards the normal text colour until it stands out from the background.
QColor legible(const QColor &color, const QColor &text, const QColor &background)
{
    constexpr double enough = 4.5;
    constexpr int steps = 10;
    for (int step = 0; step < steps; ++step) {
        const float amount = float(step) / steps;
        const QColor mixed = QColor::fromRgbF(color.redF() + (text.redF() - color.redF()) * amount,
                                              color.greenF() + (text.greenF() - color.greenF()) * amount,
                                              color.blueF() + (text.blueF() - color.blueF()) * amount);
        if (contrast(mixed, background) >= enough) {
            return mixed;
        }
    }
    return text;
}
}

TextColors::TextColors(QTextDocument *document)
    : QObject(document)
    , m_document(document)
{
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &TextColors::colorSome);
}

void TextColors::setText(const QList<DiffLine> &lines, int prefix, const QString &fileName)
{
    m_lines = lines;
    m_prefix = prefix;
    if (m_fileName != fileName) {
        m_fileName = fileName;
        setDefinition(languages()->definitionForFileName(fileName));
    }
    restart();
}

void TextColors::setSyntaxShown(bool shown)
{
    if (std::exchange(m_isSyntaxShown, shown) != shown) {
        restart();
    }
}

void TextColors::setChangedWordsShown(bool shown)
{
    if (std::exchange(m_areWordsShown, shown) != shown) {
        restart();
    }
}

void TextColors::setColors(const QPalette &palette, const Backgrounds &added, const Backgrounds &removed)
{
    m_text = palette.color(QPalette::Text);
    m_added = added;
    m_removed = removed;
    setTheme(languages()->themeForPalette(palette));
    restart();
}

void TextColors::restart()
{
    m_oldState = {};
    m_newState = {};
    m_matches.clear();
    m_addedWords.clear();
    m_next = m_lines.isEmpty() ? QTextBlock() : m_document->begin();
    // The first lines get their colours at once, so that they don't flicker.
    colorSome();
}

void TextColors::colorSome()
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (m_next.isValid() && m_next.blockNumber() < m_lines.size()) {
        if (elapsed.hasExpired(stepMilliseconds)) {
            m_timer.start();
            return;
        }
        colorBlock(m_next);
        m_next = m_next.next();
    }
    m_timer.stop();
}

void TextColors::colorBlock(const QTextBlock &block)
{
    using Kind = DiffLine::Kind;
    const int line = block.blockNumber();
    const Kind kind = m_lines[line].kind;
    m_formats.clear();
    if (kind == Kind::Hunk) {
        // The lines between the hunks are missing, so what they started is unknown.
        m_oldState = {};
        m_newState = {};
    } else if (kind == Kind::Context || kind == Kind::Added || kind == Kind::Removed) {
        if (m_isSyntaxShown && definition().isValid()) {
            colorSyntax(block.text().sliced(m_prefix), kind);
            if (kind != Kind::Context) {
                // The theme's colours are meant for its own background.
                const QColor background = kind == Kind::Added ? m_added.line : m_removed.line;
                for (QTextLayout::FormatRange &range : m_formats) {
                    if (range.format.hasProperty(QTextFormat::ForegroundBrush)) {
                        range.format.setForeground(legible(range.format.foreground().color(), m_text, background));
                    }
                }
            }
        }
        if (m_areWordsShown && kind != Kind::Context) {
            if (kind == Kind::Removed && m_lines.value(line - 1).kind != Kind::Removed) {
                matchChange(block);
            }
            markWords(block, kind);
        }
    }
    if (m_formats != block.layout()->formats()) {
        block.layout()->setFormats(m_formats);
        m_document->markContentsDirty(block.position(), block.length());
    }
}

void TextColors::colorSyntax(const QString &text, DiffLine::Kind kind)
{
    if (kind == DiffLine::Kind::Removed) {
        m_oldState = highlight(text, m_oldState);
        return;
    }
    if (kind == DiffLine::Kind::Context) {
        if (m_oldState == m_newState) {
            m_newState = highlight(text, m_newState);
            m_oldState = m_newState;
            return;
        }
        // A comment that began on one side only, for example. The colours shown are those of the new side.
        m_oldState = highlight(text, m_oldState);
        m_formats.clear();
    }
    m_newState = highlight(text, m_newState);
}

KSyntaxHighlighting::State TextColors::highlight(const QString &text, const KSyntaxHighlighting::State &state)
{
    return text.size() > longestLine ? state : highlightLine(text, state);
}

void TextColors::applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format)
{
    if (length == 0 || format.isDefaultTextStyle(theme())) {
        return;
    }
    QTextCharFormat style;
    if (format.hasTextColor(theme())) {
        style.setForeground(format.textColor(theme()));
    }
    if (format.isBold(theme())) {
        style.setFontWeight(QFont::Bold);
    }
    if (format.isItalic(theme())) {
        style.setFontItalic(true);
    }
    if (format.isUnderline(theme())) {
        style.setFontUnderline(true);
    }
    if (format.isStrikeThrough(theme())) {
        style.setFontStrikeOut(true);
    }
    m_formats.append({.start = m_prefix + offset, .length = length, .format = style});
}

void TextColors::matchChange(const QTextBlock &first)
{
    using Kind = DiffLine::Kind;
    m_matches.clear();
    m_addedWords.clear();
    // The texts must outlive the views of them.
    QStringList texts;
    QList<int> removed;
    QList<int> added;
    for (QTextBlock block = first; block.isValid() && block.blockNumber() < m_lines.size(); block = block.next()) {
        const Kind kind = m_lines[block.blockNumber()].kind;
        if (kind != Kind::Removed && kind != Kind::Added && kind != Kind::NoNewline) {
            break;
        }
        if (kind != Kind::NoNewline) {
            (kind == Kind::Removed ? removed : added).append(block.blockNumber());
            texts.append(block.text().sliced(m_prefix));
        }
    }
    const QList<QStringView> views(texts.cbegin(), texts.cend());
    const QList<qsizetype> matches = matchLines(views.first(removed.size()), views.sliced(removed.size()));
    for (qsizetype i = 0; i < matches.size(); ++i) {
        if (matches[i] >= 0) {
            m_matches.insert(removed[i], added[matches[i]]);
        }
    }
}

void TextColors::markWords(const QTextBlock &block, DiffLine::Kind kind)
{
    const int line = block.blockNumber();
    QList<TextRange> words;
    if (kind == DiffLine::Kind::Added) {
        words = m_addedWords.value(line);
    } else if (const auto match = m_matches.constFind(line); match != m_matches.cend()) {
        const QString before = block.text();
        const QString after = m_document->findBlockByNumber(*match).text();
        const WordChanges changes = changedWords(QStringView(before).sliced(m_prefix), QStringView(after).sliced(m_prefix));
        words = changes.before;
        m_addedWords.insert(*match, changes.after);
    }
    QTextCharFormat style;
    style.setBackground(kind == DiffLine::Kind::Added ? m_added.word : m_removed.word);
    for (const TextRange &word : std::as_const(words)) {
        m_formats.append({.start = int(m_prefix + word.start), .length = int(word.length), .format = style});
    }
}
