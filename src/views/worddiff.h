#pragma once

#include <QList>
#include <QStringView>

/// Part of a line of text, in characters.
struct TextRange {
    qsizetype start = 0;
    qsizetype length = 0;
};

/// The words in which two versions of a line differ.
struct WordChanges {
    QList<TextRange> before;
    QList<TextRange> after;
};

/// Finds the words that differ. Finds none if the lines have so little in common that marking them wouldn't help.
WordChanges changedWords(QStringView before, QStringView after);

/// For each removed line, gives the position of the added line that replaced it, or -1 if none is similar.
QList<qsizetype> matchLines(const QList<QStringView> &removed, const QList<QStringView> &added);
