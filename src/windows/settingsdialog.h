#pragma once

#include "windows/shortcuteditor.h"

#include <QDialog>

/// The user's preferences. OK stores them; until then nothing changes.
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    SettingsDialog(const QList<ShortcutEntry> &shortcuts, QWidget *parent);
};
