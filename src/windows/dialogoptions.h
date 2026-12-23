#pragma once

#include <QString>
#include <QStringList>

class QDialog;
class QDialogButtonBox;
class QLabel;
class QRadioButton;
class QVBoxLayout;

/// Plain text that wraps.
QLabel *createText(const QString &text);

/// Adds an option with an explanation below it. @p name is its object name.
QRadioButton *addOption(QVBoxLayout *layout, const QString &name, const QString &text, const QString &explanation);

/// Adds a list with a line above it that says what it holds. @p name is the list's object name.
void addItemList(QVBoxLayout *layout, const QString &name, const QString &heading, const QStringList &items);

/// The OK and Cancel buttons of a dialog. OK is called "acceptButton" and shows what it does, unless the texts are empty.
QDialogButtonBox *createButtons(QDialog *dialog, const QString &acceptText = {}, const QString &acceptIcon = {});
