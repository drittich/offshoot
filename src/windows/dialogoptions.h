#pragma once

#include <QString>
#include <QStringList>

class QLabel;
class QRadioButton;
class QVBoxLayout;

/// Plain text that wraps.
QLabel *createText(const QString &text);

/// Adds an option with an explanation below it. @p name is its object name.
QRadioButton *addOption(QVBoxLayout *layout, const QString &name, const QString &text, const QString &explanation);

/// Adds a list with a line above it that says what it holds. @p name is the list's object name.
void addItemList(QVBoxLayout *layout, const QString &name, const QString &heading, const QStringList &items);
