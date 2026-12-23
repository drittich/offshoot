#include "windows/resetdialog.h"

#include "repository/pathtext.h"
#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSet>
#include <QVBoxLayout>

namespace
{
QString introduction(const ResetEffects &effects)
{
    const QString target = i18nc("short commit hash, subject", "%1 %2", effects.target.shortId, effects.target.subject);
    if (effects.head.isDetached()) {
        return i18n("HEAD is detached, so no branch is moved. Only HEAD itself moves to this commit:\n%1", target);
    }
    return i18n("This moves the branch “%1” to this commit:\n%2", effects.head.branch, target);
}

QString leavingText(const ResetEffects &effects)
{
    if (effects.head.isDetached()) {
        return effects.leaving.isEmpty() ? i18n("No commits leave HEAD.") : i18np("%1 commit leaves HEAD.", "%1 commits leave HEAD.", effects.leaving.size());
    }
    return effects.leaving.isEmpty() ? i18n("No commits leave the branch.")
                                     : i18np("%1 commit leaves the branch.", "%1 commits leave the branch.", effects.leaving.size());
}

QString lostCommitsText(const ResetEffects &effects)
{
    if (effects.head.isDetached()) {
        return i18np("%1 of them is on no branch or tag, and will be lost.", "%1 of them are on no branch or tag, and will be lost.", effects.lost.size());
    }
    return i18np("%1 of them is on no other branch or tag, and will be lost.",
                 "%1 of them are on no other branch or tag, and will be lost.",
                 effects.lost.size());
}

/// The commits that leave, with the lost ones marked.
QStringList leavingCommits(const ResetEffects &effects)
{
    QSet<QString> lost;
    for (const Commit &commit : effects.lost) {
        lost << commit.id;
    }
    QStringList items;
    for (const Commit &commit : effects.leaving) {
        items << (lost.contains(commit.id) ? i18nc("@item short commit hash, subject", "%1 %2 (will be lost)", commit.shortId, commit.subject)
                                           : i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject));
    }
    return items;
}
}

QStringList discardedFileNames(const ResetEffects &effects)
{
    QStringList names;
    for (const ChangedFile &file : effects.discarded.files) {
        const QString path = pathText(file.path);
        names << (file.status == ChangedFile::Status::Untracked ? i18nc("@item file", "%1 (untracked, will be replaced)", path) : path);
    }
    return names;
}

ResetDialog::ResetDialog(const ResetEffects &effects, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("resetDialog"));
    setWindowTitle(effects.head.isDetached() ? i18nc("@title:window", "Reset Detached HEAD")
                                             : i18nc("@title:window", "Reset “%1”", effects.head.branch));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(createText(introduction(effects)));
    if (effects.leaving.isEmpty()) {
        layout->addWidget(createText(leavingText(effects)));
    } else {
        QString heading = leavingText(effects);
        if (!effects.lost.isEmpty()) {
            heading += QLatin1Char(' ') + lostCommitsText(effects);
        }
        addItemList(layout, QStringLiteral("leavingCommits"), heading, leavingCommits(effects));
    }

    m_soft = addOption(layout,
                       QStringLiteral("softReset"),
                       i18nc("@option:radio", "&Soft: keep files and staged changes"),
                       i18n("Your files don’t change. What you have staged and the changes from the commits that leave stay staged, ready to commit again."));
    m_mixed = addOption(layout,
                        QStringLiteral("mixedReset"),
                        i18nc("@option:radio", "&Mixed: keep files, unstage everything"),
                        i18n("Your files don’t change, but nothing is staged any more. If you edited a file after staging it, only the edited version is kept."));
    m_hard = addOption(layout,
                       QStringLiteral("hardReset"),
                       i18nc("@option:radio", "&Hard: discard all changes"),
                       i18n("Your files become as they were in the commit. All uncommitted changes to tracked files are lost for good. You will be asked again "
                            "first. Untracked files stay, unless the commit has a file in the same place."));
    if (effects.discarded.files.isEmpty()) {
        layout->addWidget(createText(i18n("There are no uncommitted changes that a hard reset would lose.")));
    } else {
        addItemList(layout,
                    QStringLiteral("lostFiles"),
                    i18np("A hard reset loses the uncommitted contents of %1 file:",
                          "A hard reset loses the uncommitted contents of %1 files:",
                          effects.discarded.files.size()),
                    discardedFileNames(effects));
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    accept->setIcon(QIcon::fromTheme(QStringLiteral("edit-undo")));
    // The dots say that another question follows.
    const auto showMode = [this, accept] {
        accept->setText(m_hard->isChecked() ? i18nc("@action:button", "Reset…") : i18nc("@action:button", "Reset"));
    };
    connect(m_hard, &QRadioButton::toggled, accept, showMode);
    showMode();
    layout->addWidget(buttons);

    setMinimumWidth(80 * fontMetrics().averageCharWidth());
    m_mixed->setChecked(true);
    m_mixed->setFocus();
}

ResetMode ResetDialog::mode() const
{
    return m_hard->isChecked() ? ResetMode::Hard : m_soft->isChecked() ? ResetMode::Soft : ResetMode::Mixed;
}
