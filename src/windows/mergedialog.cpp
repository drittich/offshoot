#include "windows/mergedialog.h"

#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

MergeDialog::MergeDialog(const QString &currentBranch, const QList<MergeSource> &sources, bool hasSuggestion, QWidget *parent)
    : QDialog(parent)
    , m_sources(sources)
    , m_source(new QComboBox)
{
    setObjectName(QStringLiteral("mergeDialog"));
    setWindowTitle(i18nc("@title:window", "Merge"));

    m_source->setObjectName(QStringLiteral("mergeSource"));
    m_source->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_source->setMinimumContentsLength(40);
    m_source->setPlaceholderText(i18n("Choose a branch"));
    for (const MergeSource &source : sources) {
        m_source->addItem(source.text);
    }
    m_source->setCurrentIndex(hasSuggestion ? 0 : -1);

    auto *target = new QLabel(currentBranch);
    target->setObjectName(QStringLiteral("mergeTarget"));
    target->setTextFormat(Qt::PlainText);

    auto *form = new QFormLayout;
    form->addRow(i18nc("@label:listbox", "&Merge:"), m_source);
    form->addRow(i18nc("@label the branch to merge into", "Into:"), target);

    auto *choices = new QVBoxLayout;
    QRadioButton *fastForward = addOption(choices,
                                          QStringLiteral("mergeFastForward"),
                                          i18nc("@option:radio", "&Fast-forward if possible"),
                                          i18n("If the current branch has no commits of its own, it just moves forward. Otherwise this creates a merge commit."));
    m_mergeCommit = addOption(choices,
                              QStringLiteral("mergeCommit"),
                              i18nc("@option:radio", "&Always create a merge commit"),
                              i18n("The history will show that there was a separate branch (no fast-forward)."));
    m_squash = addOption(choices,
                         QStringLiteral("mergeSquash"),
                         i18nc("@option:radio", "&Squash"),
                         i18n("Stages all the changes for you to commit as one. The history won’t show a merge."));
    fastForward->setChecked(true);

    QDialogButtonBox *buttons = createButtons(this, i18nc("@action:button", "Merge"), QStringLiteral("vcs-merge"));
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setEnabled(hasSuggestion);
    connect(m_source, &QComboBox::currentIndexChanged, accept, [accept](int index) {
        accept->setEnabled(index >= 0);
    });

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addLayout(choices);
    layout->addStretch(1);
    layout->addWidget(buttons);
    if (hasSuggestion) {
        fastForward->setFocus();
    } else {
        m_source->setFocus();
    }
}

MergeSource MergeDialog::source() const
{
    return m_sources.value(m_source->currentIndex());
}

MergeMode MergeDialog::mode() const
{
    if (m_squash->isChecked()) {
        return MergeMode::Squash;
    }
    return m_mergeCommit->isChecked() ? MergeMode::MergeCommit : MergeMode::FastForward;
}
