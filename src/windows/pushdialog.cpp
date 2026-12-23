#include "windows/pushdialog.h"

#include "windows/dialogoptions.h"
#include "windows/remotebranchfields.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

PushDialog::PushDialog(const Remotes &remotes, const Refs &refs, const QString &branch, const QString &introduction, QWidget *parent)
    : QDialog(parent)
    , m_remotes(remotes)
    , m_refs(refs)
    , m_current(branch)
    , m_introduction(introduction)
    , m_branch(new QComboBox)
    , m_target(new RemoteBranchFields(remotes, refs, branch))
    , m_notice(createText({}))
    , m_setUpstream(new QCheckBox)
    , m_overwrite(new QCheckBox(i18nc("@option:check", "&Force push, replacing the remote branch")))
    , m_tags(new QListWidget)
{
    setObjectName(QStringLiteral("pushDialog"));
    setWindowTitle(i18nc("@title:window", "Push"));

    m_branch->setObjectName(QStringLiteral("localBranch"));
    for (const Ref &ref : std::as_const(m_refs.all)) {
        if (ref.kind == Ref::Kind::LocalBranch) {
            m_branch->addItem(ref.name);
        }
    }
    m_branch->setCurrentIndex(m_branch->findText(branch, Qt::MatchFixedString | Qt::MatchCaseSensitive));
    m_notice->setObjectName(QStringLiteral("pushNotice"));
    m_setUpstream->setObjectName(QStringLiteral("pushUpstream"));
    m_overwrite->setObjectName(QStringLiteral("pushForce"));

    m_tags->setObjectName(QStringLiteral("pushTags"));
    m_tags->setUniformItemSizes(true);
    for (const Ref &ref : std::as_const(m_refs.all)) {
        if (ref.kind == Ref::Kind::Tag) {
            auto *item = new QListWidgetItem(ref.name, m_tags);
            item->setData(Qt::UserRole, ref.fullName);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
        }
    }

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_notice);
    auto *form = new QFormLayout;
    form->addRow(i18nc("@label:listbox", "&Local branch:"), m_branch);
    layout->addLayout(form);
    layout->addWidget(m_target);
    layout->addWidget(m_setUpstream);
    layout->addWidget(m_overwrite);
    if (m_tags->count() > 0) {
        auto *heading = new QLabel(i18nc("@label:listbox", "Also push these &tags:"));
        heading->setBuddy(m_tags);
        layout->addWidget(heading);
        layout->addWidget(m_tags, 1);
    } else {
        m_tags->setParent(this);
        m_tags->hide();
        layout->addStretch(1);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setText(i18nc("@action:button", "Push"));
    m_accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-push")));
    layout->addWidget(buttons);

    connect(m_branch, &QComboBox::currentIndexChanged, this, &PushDialog::suggest);
    connect(m_target, &RemoteBranchFields::changed, this, &PushDialog::check);
    suggest();
    if (m_branch->currentIndex() < 0) {
        m_branch->setFocus();
    } else {
        m_target->setFocus();
    }
}

PushOptions PushDialog::options() const
{
    QList<QByteArray> tags;
    for (int row = 0; row < m_tags->count(); ++row) {
        if (const QListWidgetItem *item = m_tags->item(row); item->checkState() == Qt::Checked) {
            tags << item->data(Qt::UserRole).toByteArray();
        }
    }
    return {
        .source = branch().fullName,
        .remote = m_target->remote(),
        .branch = m_target->branch(),
        .tags = tags,
        .setUpstream = m_setUpstream->isEnabled() && m_setUpstream->isChecked(),
    };
}

std::optional<Ref> PushDialog::overwritten() const
{
    const Ref *target = knownTarget();
    return target && m_overwrite->isChecked() ? std::optional(*target) : std::nullopt;
}

Ref PushDialog::branch() const
{
    const auto branch = std::ranges::find_if(m_refs.all, [this](const Ref &ref) {
        return ref.kind == Ref::Kind::LocalBranch && ref.name == m_branch->currentText();
    });
    return branch == m_refs.all.end() ? Ref{} : *branch;
}

void PushDialog::suggest()
{
    const QString branch = m_branch->currentText();
    m_target->suggestFor(branch);
    // A branch can also follow another local one. That isn't an upstream to push to, but may be wanted.
    m_setUpstream->setChecked(m_remotes.followedRef.value(branch).isEmpty());
    check();
}

void PushDialog::check()
{
    const QString notice = explanation();
    m_notice->setText(notice);
    m_notice->setVisible(!notice.isEmpty());

    const bool isValid = m_branch->currentIndex() >= 0 && m_target->branchProblem().isEmpty();
    m_setUpstream->setEnabled(isValid && !isUpstream());
    m_setUpstream->setText(isValid ? i18nc("@option:check", "Use “%1/%2” as the &upstream from now on", m_target->remote(), m_target->branch())
                                   : i18nc("@option:check", "Use this as the &upstream from now on"));
    // Without knowing where the remote branch is, nobody could say what would be lost.
    m_overwrite->setEnabled(isValid && knownTarget());
    if (!m_overwrite->isEnabled()) {
        m_overwrite->setChecked(false);
    }
    m_accept->setEnabled(isValid);
}

QString PushDialog::explanation() const
{
    QStringList parts;
    if (!m_introduction.isEmpty()) {
        parts << m_introduction;
    }
    if (m_current.isEmpty()) {
        parts << i18n("HEAD is detached, so there is no current branch. Choose which one to push.");
    }
    const QString branch = m_branch->currentText();
    if (branch.isEmpty()) {
        return parts.join(QLatin1Char('\n'));
    }

    const QString target = m_target->remote() + QLatin1Char('/') + m_target->branch();
    const bool isNew = m_target->branchProblem().isEmpty() && !knownTarget();
    if (!m_remotes.upstreamOf(branch)) {
        parts << i18n("The branch “%1” has no upstream on a remote yet.", branch);
    }
    if (isUpstream() && isNew) {
        parts << i18n("As of the last fetch, the upstream “%1” no longer exists. Pushing creates it again.", target);
    } else if (isUpstream() && branch != m_target->branch()) {
        parts << i18n("“%1” follows “%2”, a branch of another name. Pushing adds its commits there.", branch, target);
    } else if (isNew) {
        parts << i18n("As of the last fetch, “%1” has no branch “%2”. It will be created.", m_target->remote(), m_target->branch());
    }
    return parts.join(QLatin1Char('\n'));
}

const Ref *PushDialog::knownTarget() const
{
    const auto target = std::ranges::find_if(m_refs.all, [this](const Ref &ref) {
        return ref.kind == Ref::Kind::RemoteBranch && m_refs.remoteOf(ref) == m_target->remote() && m_refs.nameOnRemote(ref) == m_target->branch();
    });
    return target == m_refs.all.end() ? nullptr : &*target;
}

bool PushDialog::isUpstream() const
{
    const std::optional<PullSource> upstream = m_remotes.upstreamOf(m_branch->currentText());
    return upstream && upstream->remote == m_target->remote() && upstream->branch == m_target->branch();
}
