#include "windows/mainlinedialog.h"

#include "windows/dialogoptions.h"
#include "windows/windowsizes.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

MainlineDialog::MainlineDialog(ApplyMode mode, const Commit &merge, const QList<Commit> &parents, QWidget *parent)
    : QDialog(parent)
    , m_parents(new QListWidget)
{
    const bool isRevert = mode == ApplyMode::Revert;
    setObjectName(QStringLiteral("mainlineDialog"));
    setWindowTitle(isRevert ? i18nc("@title:window", "Revert Merge Commit") : i18nc("@title:window", "Cherry-Pick Merge Commit"));

    m_parents->setObjectName(QStringLiteral("mainlineParents"));
    for (qsizetype i = 0; i < parents.size(); ++i) {
        m_parents->addItem(i18nc("@item number of a parent, short commit hash, subject", "%1: %2 %3", i + 1, parents[i].shortId, parents[i].subject));
    }

    auto *label = new QLabel(i18nc("@label:listbox", "&Mainline parent:"));
    label->setBuddy(m_parents);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    accept->setText(isRevert ? i18nc("@action:button", "Revert") : i18nc("@action:button", "Cherry-Pick"));
    accept->setIcon(QIcon::fromTheme(isRevert ? QStringLiteral("edit-undo") : QStringLiteral("vcs-commit-cherry-pick")));
    accept->setEnabled(false);
    connect(m_parents, &QListWidget::itemSelectionChanged, accept, [this, accept] {
        accept->setEnabled(!m_parents->selectedItems().isEmpty());
    });

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(createText(isRevert ? i18n("“%1” is a merge commit. Choose the parent whose line of history to keep. What the merge brought into it "
                                                 "from the other parents will be undone.",
                                                 merge.subject)
                                          : i18n("“%1” is a merge commit. Choose the parent to compare it with. What the merge brought into it from the "
                                                 "other parents will be applied.",
                                                 merge.subject)));
    layout->addWidget(label);
    layout->addWidget(m_parents, 1);
    layout->addWidget(buttons);
    resizeToText(this, 62, 16);
    m_parents->setFocus();
}

int MainlineDialog::mainline() const
{
    return m_parents->currentRow() + 1;
}
