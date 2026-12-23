#include "windows/pulldialog.h"

#include "windows/dialogoptions.h"
#include "windows/remotebranchfields.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

PullDialog::PullDialog(const Remotes &remotes, const Refs &refs, const Situation &situation, QWidget *parent)
    : QDialog(parent)
    , m_source(new RemoteBranchFields(remotes, refs, situation.branch))
    , m_default(new QCheckBox(i18nc("@option:check", "&Use this choice for Quick Pull or Fetch from now on")))
{
    setObjectName(QStringLiteral("pullDialog"));
    setWindowTitle(situation.branch.isEmpty() ? i18nc("@title:window", "Pull") : i18nc("@title:window", "Pull into “%1”", situation.branch));

    QString explanation = situation.problem.isEmpty() ? situation.explanation : situation.problem;
    if (const std::optional<PullSource> local = remotes.localUpstreamOf(situation.branch); explanation.isEmpty() && local) {
        explanation = i18n("“%1” follows the local branch “%2”. Quick Pull takes the commits from there. Here you can choose a branch on a remote instead.",
                           situation.branch,
                           local->branch);
    } else if (explanation.isEmpty() && !remotes.upstreamOf(situation.branch)) {
        explanation = i18n("The branch “%1” has no upstream on a remote, so choose where to pull from.", situation.branch);
    }

    auto *layout = new QVBoxLayout(this);
    if (!explanation.isEmpty()) {
        QLabel *notice = createText(explanation);
        notice->setObjectName(QStringLiteral("pullNotice"));
        layout->addWidget(notice);
    }
    layout->addWidget(m_source);
    if (situation.source) {
        m_source->choose(situation.source->remote, situation.source->branch);
    }
    m_merge = addOption(layout,
                        QStringLiteral("pullMerge"),
                        i18nc("@option:radio", "M&erge"),
                        i18n("If the current branch has no commits of its own, it just moves forward. Otherwise this creates a merge commit."));
    m_rebase = addOption(layout,
                         QStringLiteral("pullRebase"),
                         i18nc("@option:radio", "&Rebase"),
                         i18n("Puts the current branch’s own commits on top of the remote branch, with new ids."));
    m_fetchOnly = addOption(layout,
                            QStringLiteral("pullFetchOnly"),
                            i18nc("@option:radio", "&Fetch only"),
                            i18n("Gets everything new from the remote. The current branch and your files stay as they are."));
    m_default->setObjectName(QStringLiteral("pullDefault"));
    layout->addWidget(m_default);
    layout->addStretch(1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-pull")));
    layout->addWidget(buttons);

    const bool canPull = situation.problem.isEmpty();
    m_merge->setEnabled(canPull);
    m_rebase->setEnabled(canPull);
    const PullAction suggested = canPull ? situation.action : PullAction::FetchOnly;
    (suggested == PullAction::Merge ? m_merge : suggested == PullAction::Rebase ? m_rebase : m_fetchOnly)->setChecked(true);

    connect(m_fetchOnly, &QRadioButton::toggled, m_source, [this](bool isFetch) {
        m_source->setBranchNeeded(!isFetch);
    });
    connect(m_source, &RemoteBranchFields::changed, this, &PullDialog::check);
    m_source->setBranchNeeded(!m_fetchOnly->isChecked());
    m_source->setFocus();
}

PullAction PullDialog::action() const
{
    if (m_fetchOnly->isChecked()) {
        return PullAction::FetchOnly;
    }
    return m_rebase->isChecked() ? PullAction::Rebase : PullAction::Merge;
}

QString PullDialog::remote() const
{
    return m_source->remote();
}

QString PullDialog::branch() const
{
    return m_source->branch();
}

bool PullDialog::isNewDefault() const
{
    return m_default->isChecked();
}

void PullDialog::check()
{
    const bool isFetch = m_fetchOnly->isChecked();
    m_accept->setEnabled(isFetch || m_source->branchProblem().isEmpty());
    m_accept->setText(isFetch ? i18nc("@action:button", "Fetch") : i18nc("@action:button", "Pull"));
}
