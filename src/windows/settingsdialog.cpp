#include "windows/settingsdialog.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QPushButton>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(const QList<ShortcutEntry> &shortcuts, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(i18nc("@title:window", "Settings: Keyboard Shortcuts"));

    auto *editor = new ShortcutEditor(shortcuts);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(editor, 1);
    layout->addWidget(buttons);

    accept->setEnabled(!editor->hasClash());
    connect(editor, &ShortcutEditor::changed, accept, [editor, accept] {
        accept->setEnabled(!editor->hasClash());
    });
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, editor, &ShortcutEditor::restoreDefaults);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(this, &QDialog::accepted, editor, [editor] {
        ShortcutSettings::instance()->save(editor->changes());
    });
    resize(90 * fontMetrics().averageCharWidth(), 35 * fontMetrics().lineSpacing());
    editor->setFocus();
}
