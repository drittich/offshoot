#include "views/worddiff.h"

#include <algorithm>
#include <vector>

namespace
{
/// Beyond these sizes, comparing takes too long for the UI. Lines of code are far below them.
constexpr qsizetype longestLine = 10'000;
constexpr qsizetype mostWordPairs = 1'000'000;
constexpr qsizetype mostLinePairs = 10'000;

/// The least share of two lines that must be equal for them to count as versions of each other.
constexpr double leastSimilarity = 0.4;

enum class CharacterClass {
    Word,
    Space,
    Symbol,
};

CharacterClass classOf(QChar character)
{
    if (character.isLetterOrNumber() || character.isMark() || character == u'_') {
        return CharacterClass::Word;
    }
    return character.isSpace() ? CharacterClass::Space : CharacterClass::Symbol;
}

/// Splits a line into words, runs of spaces, and single symbols.
std::vector<QStringView> split(QStringView line)
{
    std::vector<QStringView> words;
    if (line.size() > longestLine) {
        return words;
    }
    for (qsizetype start = 0; start < line.size();) {
        const CharacterClass kind = classOf(line[start]);
        qsizetype end = start + 1;
        if (kind != CharacterClass::Symbol) {
            while (end < line.size() && classOf(line[end]) == kind) {
                ++end;
            }
        } else if (line[start].isHighSurrogate() && end < line.size()) {
            ++end;
        }
        words.push_back(line.sliced(start, end - start));
        start = end;
    }
    return words;
}

/// How much a word counts towards similarity: nothing for spaces, which any two lines share.
qsizetype weight(QStringView word)
{
    return word.front().isSpace() ? 0 : word.size();
}

qsizetype totalWeight(const std::vector<QStringView> &words)
{
    qsizetype total = 0;
    for (const QStringView word : words) {
        total += weight(word);
    }
    return total;
}

bool isSimilar(qsizetype common, qsizetype before, qsizetype after)
{
    return common > 0 && 2.0 * double(common) >= leastSimilarity * double(before + after);
}

/// Which words of both lines belong to their longest common subsequence.
struct CommonWords {
    std::vector<bool> before;
    std::vector<bool> after;
};

CommonWords findCommonWords(const std::vector<QStringView> &before, const std::vector<QStringView> &after)
{
    CommonWords common{std::vector<bool>(before.size()), std::vector<bool>(after.size())};
    size_t start = 0;
    size_t beforeEnd = before.size();
    size_t afterEnd = after.size();
    while (start < beforeEnd && start < afterEnd && before[start] == after[start]) {
        common.before[start] = common.after[start] = true;
        ++start;
    }
    while (beforeEnd > start && afterEnd > start && before[beforeEnd - 1] == after[afterEnd - 1]) {
        common.before[--beforeEnd] = common.after[--afterEnd] = true;
    }

    const size_t rows = beforeEnd - start;
    const size_t columns = afterEnd - start;
    if (rows == 0 || columns == 0 || qsizetype(rows * columns) > mostWordPairs) {
        return common;
    }
    // best[row, column] is the most that the words from there on have in common.
    std::vector<quint32> table((rows + 1) * (columns + 1));
    const auto best = [&](size_t row, size_t column) -> quint32 & {
        return table[row * (columns + 1) + column];
    };
    for (size_t row = rows; row-- > 0;) {
        for (size_t column = columns; column-- > 0;) {
            const QStringView word = before[start + row];
            best(row, column) = word == after[start + column] ? best(row + 1, column + 1) + quint32(word.size())
                                                              : std::max(best(row + 1, column), best(row, column + 1));
        }
    }
    for (size_t row = 0, column = 0; row < rows && column < columns;) {
        if (before[start + row] == after[start + column]) {
            common.before[start + row++] = common.after[start + column++] = true;
        } else if (best(row + 1, column) >= best(row, column + 1)) {
            ++row;
        } else {
            ++column;
        }
    }
    return common;
}

/// The words that aren't common, with neighbours joined.
QList<TextRange> changedRanges(const std::vector<QStringView> &words, const std::vector<bool> &isCommon)
{
    QList<TextRange> ranges;
    qsizetype position = 0;
    for (size_t i = 0; i < words.size(); ++i) {
        const qsizetype length = words[i].size();
        if (!isCommon[i]) {
            if (!ranges.isEmpty() && ranges.last().start + ranges.last().length == position) {
                ranges.last().length += length;
            } else {
                ranges.append({position, length});
            }
        }
        position += length;
    }
    return ranges;
}

/// A line's words in a fixed order, for a quick estimate of what two lines share.
struct SortedLine {
    std::vector<QStringView> words;
    qsizetype weight = 0;
};

QList<SortedLine> sortWords(const QList<QStringView> &lines)
{
    QList<SortedLine> sorted;
    sorted.reserve(lines.size());
    for (const QStringView line : lines) {
        SortedLine entry{.words = split(line)};
        entry.weight = totalWeight(entry.words);
        std::ranges::sort(entry.words);
        sorted.append(entry);
    }
    return sorted;
}

/// Between 0 and 1, or 0 if the lines are too different to be versions of each other.
double similarity(const SortedLine &before, const SortedLine &after)
{
    qsizetype common = 0;
    for (auto left = before.words.begin(), right = after.words.begin(); left != before.words.end() && right != after.words.end();) {
        if (*left == *right) {
            common += weight(*left);
            ++left;
            ++right;
        } else if (*left < *right) {
            ++left;
        } else {
            ++right;
        }
    }
    return isSimilar(common, before.weight, after.weight) ? 2.0 * double(common) / double(before.weight + after.weight) : 0;
}
}

WordChanges changedWords(QStringView before, QStringView after)
{
    const std::vector<QStringView> beforeWords = split(before);
    const std::vector<QStringView> afterWords = split(after);
    const CommonWords common = findCommonWords(beforeWords, afterWords);
    qsizetype commonWeight = 0;
    for (size_t i = 0; i < beforeWords.size(); ++i) {
        commonWeight += common.before[i] ? weight(beforeWords[i]) : 0;
    }
    if (!isSimilar(commonWeight, totalWeight(beforeWords), totalWeight(afterWords))) {
        return {};
    }
    return {changedRanges(beforeWords, common.before), changedRanges(afterWords, common.after)};
}

QList<qsizetype> matchLines(const QList<QStringView> &removed, const QList<QStringView> &added)
{
    QList<qsizetype> matches(removed.size(), -1);
    const qsizetype rows = removed.size();
    const qsizetype columns = added.size();
    if (rows * columns > mostLinePairs) {
        for (qsizetype i = 0; i < std::min(rows, columns); ++i) {
            matches[i] = i;
        }
        return matches;
    }

    const QList<SortedLine> before = sortWords(removed);
    const QList<SortedLine> after = sortWords(added);
    std::vector<double> similarities(size_t(rows * columns));
    // best[row, column] is the greatest total similarity of the lines from there on, keeping their order.
    std::vector<double> table(size_t((rows + 1) * (columns + 1)));
    const auto best = [&](qsizetype row, qsizetype column) -> double & {
        return table[size_t(row * (columns + 1) + column)];
    };
    for (qsizetype row = rows; row-- > 0;) {
        for (qsizetype column = columns; column-- > 0;) {
            const double similar = similarity(before[row], after[column]);
            similarities[size_t(row * columns + column)] = similar;
            best(row, column) = std::max({best(row + 1, column), best(row, column + 1), similar > 0 ? best(row + 1, column + 1) + similar : 0});
        }
    }
    for (qsizetype row = 0, column = 0; row < rows && column < columns;) {
        const double similar = similarities[size_t(row * columns + column)];
        if (similar > 0 && best(row, column) == best(row + 1, column + 1) + similar) {
            matches[row++] = column++;
        } else if (best(row, column) == best(row + 1, column)) {
            ++row;
        } else {
            ++column;
        }
    }
    return matches;
}
