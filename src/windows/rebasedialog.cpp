#include "windows/rebasedialog.h"

#include "repository/pathtext.h"
#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
QStringList describe(const QList<Commit> &commits)
{
    QStringList items;
    for (const Commit &commit : commits) {
        items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
    }
    return items;
}
}

RebaseDialog::RebaseDialog(const QString &branch, const Commit &onto, const RebasePlan &plan, const QString &rewrittenBranch, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("rebaseDialog"));
    setWindowTitle(i18nc("@title:window", "Rebase “%1”", branch));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(createText(i18n("This puts the branch “%1” on top of this commit:\n%2", branch, describe({onto}).first())));
    if (plan.moved.isEmpty()) {
        layout->addWidget(createText(i18n("The branch has no commits to move, so it just moves to that commit.")));
    } else {
        addItemList(layout,
                    QStringLiteral("movedCommits"),
                    i18np("%1 commit is moved:", "%1 commits are moved, in this order:", plan.moved.size()),
                    describe(plan.moved));
    }
    if (!rewrittenBranch.isEmpty()) {
        QLabel *warning = createText(i18n("Commits have been removed from “%1” that this branch still has. If they are among those above, the rebase "
                                          "brings them back.",
                                          rewrittenBranch));
        warning->setObjectName(QStringLiteral("rewrittenWarning"));
        layout->addWidget(warning);
    }
    if (!plan.alreadyThere.isEmpty()) {
        addItemList(layout,
                    QStringLiteral("alreadyThere"),
                    i18np("%1 commit is left out, because the same changes are already there:",
                          "%1 commits are left out, because the same changes are already there:",
                          plan.alreadyThere.size()),
                    describe(plan.alreadyThere));
    }
    if (plan.mergeCount > 0) {
        layout->addWidget(createText(i18np("%1 merge commit isn’t kept. The commits it merged are put one after another.",
                                           "%1 merge commits aren’t kept. The commits they merged are put one after another.",
                                           plan.mergeCount)));
    }
    if (!plan.moved.isEmpty()) {
        layout->addWidget(createText(i18n("Moved commits get new ids. If the branch was already pushed, it will have to be force pushed.")));
    }
    if (!plan.uncommitted.isEmpty()) {
        QStringList files;
        for (const ChangedFile &file : plan.uncommitted) {
            files << pathText(file.path);
        }
        addItemList(layout,
                    QStringLiteral("uncommittedFiles"),
                    i18np("Git can’t rebase while there are uncommitted changes. Commit or stash those in this file first:",
                          "Git can’t rebase while there are uncommitted changes. Commit or stash those in these %1 files first:",
                          files.size()),
                    files);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    accept->setText(i18nc("@action:button", "Rebase"));
    accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-merge")));
    accept->setEnabled(plan.uncommitted.isEmpty());
    layout->addWidget(buttons);

    setMinimumWidth(80 * fontMetrics().averageCharWidth());
    (accept->isEnabled() ? accept : buttons->button(QDialogButtonBox::Cancel))->setFocus();
}
