#include "windows/remotebranchfields.h"

#include "repository/refname.h"
#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>

RemoteBranchFields::RemoteBranchFields(const Remotes &remotes, const Refs &refs, const QString &localBranch, QWidget *parent)
    : QWidget(parent)
    , m_remotes(remotes)
    , m_refs(refs)
    , m_localBranch(localBranch)
    , m_remote(new QComboBox)
    , m_branch(new QComboBox)
    , m_problem(createText({}))
{
    m_remote->setObjectName(QStringLiteral("remote"));
    for (const Remote &remote : remotes.all) {
        m_remote->addItem(remote.name);
    }
    if (const Remote *suggested = remotes.defaultFor(localBranch)) {
        m_remote->setCurrentText(suggested->name);
    }

    m_branch->setObjectName(QStringLiteral("remoteBranch"));
    m_branch->setEditable(true);
    m_branch->setInsertPolicy(QComboBox::NoInsert);
    m_branch->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_branch->setMinimumContentsLength(40);
    // Suggest names, but never complete or replace what the user typed without asking.
    m_branch->completer()->setCompletionMode(QCompleter::PopupCompletion);
    m_branch->completer()->setCaseSensitivity(Qt::CaseSensitive);

    m_problem->setObjectName(QStringLiteral("branchProblem"));
    m_problem->setMinimumHeight(fontMetrics().lineSpacing());

    auto *form = new QFormLayout(this);
    form->setContentsMargins({});
    form->addRow(i18nc("@label:listbox", "Re&mote:"), m_remote);
    form->addRow(i18nc("@label:listbox a branch on the remote", "&Branch:"), m_branch);
    form->addRow(QString(), m_problem);
    setFocusProxy(m_remote);

    listBranches();
    check();
    connect(m_remote, &QComboBox::currentIndexChanged, this, &RemoteBranchFields::listBranches);
    connect(m_branch, &QComboBox::editTextChanged, this, &RemoteBranchFields::check);
}

void RemoteBranchFields::suggestFor(const QString &localBranch)
{
    m_localBranch = localBranch;
    m_suggestsNewBranch = true;
    if (const Remote *suggested = m_remotes.defaultFor(localBranch)) {
        m_remote->setCurrentText(suggested->name);
    }
    listBranches();
}

void RemoteBranchFields::choose(const QString &remote, const QString &branch)
{
    m_remote->setCurrentText(remote);
    m_branch->setCurrentText(branch);
}

QString RemoteBranchFields::remote() const
{
    return m_remote->currentText();
}

QString RemoteBranchFields::branch() const
{
    return m_branch->currentText().trimmed();
}

QString RemoteBranchFields::branchProblem() const
{
    return refNameProblem(Ref::Kind::LocalBranch, branch(), {});
}

void RemoteBranchFields::setBranchNeeded(bool isNeeded)
{
    m_branch->setEnabled(isNeeded);
    check();
}

void RemoteBranchFields::listBranches()
{
    QStringList names;
    for (const Ref &ref : std::as_const(m_refs.all)) {
        if (ref.kind == Ref::Kind::RemoteBranch && m_refs.remoteOf(ref) == remote()) {
            names << m_refs.nameOnRemote(ref);
        }
    }
    QString suggested;
    if (const std::optional<PullSource> upstream = m_remotes.upstreamOf(m_localBranch); upstream && upstream->remote == remote()) {
        suggested = upstream->branch;
    } else if (m_suggestsNewBranch || names.contains(m_localBranch)) {
        suggested = m_localBranch;
    }
    m_branch->clear();
    m_branch->addItems(names);
    m_branch->setCurrentIndex(int(names.indexOf(suggested)));
    m_branch->setEditText(suggested);
}

void RemoteBranchFields::check()
{
    // An empty field needs no explanation.
    m_problem->setText(m_branch->isEnabled() && !branch().isEmpty() ? branchProblem() : QString());
    m_branch->setAccessibleDescription(m_problem->text());
    Q_EMIT changed();
}
