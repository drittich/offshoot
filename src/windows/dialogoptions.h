#pragma once

#include <QString>

class QLabel;
class QRadioButton;
class QVBoxLayout;

/// Plain text that wraps.
QLabel *createText(const QString &text);

/// Adds an option with an explanation below it. @p name is its object name.
QRadioButton *addOption(QVBoxLayout *layout, const QString &name, const QString &text, const QString &explanation);
