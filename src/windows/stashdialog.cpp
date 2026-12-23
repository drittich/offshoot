#include "windows/stashdialog.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

StashDialog::StashDialog(const WorkingTreeStatus &status, QWidget *parent)
    : QDialog(parent)
    , m_hasTracked(!status.tracked().isEmpty())
    , m_message(new QLineEdit)
    , m_problem(new QLabel)
{
    setObjectName(QStringLiteral("stashDialog"));
    setWindowTitle(i18nc("@title:window", "Stash Changes"));

    const auto untracked = std::ranges::count(status.unstaged, ChangedFile::Status::Untracked, &ChangedFile::status);
    m_hasUntracked = untracked > 0;
    m_includeUntracked = new QCheckBox(m_hasUntracked ? i18ncp("@option:check", "Include %1 &untracked file", "Include %1 &untracked files", untracked)
                                                      : i18nc("@option:check", "Include &untracked files"));
    m_includeUntracked->setObjectName(QStringLiteral("includeUntracked"));
    m_includeUntracked->setEnabled(m_hasUntracked);
    m_message->setObjectName(QStringLiteral("stashMessage"));
    m_message->setPlaceholderText(i18n("Optional"));
    m_problem->setObjectName(QStringLiteral("stashProblem"));
    m_problem->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setText(i18nc("@action:button", "Stash"));
    m_accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-stash")));

    auto *form = new QFormLayout;
    form->addRow(i18nc("@label:textbox", "&Message:"), m_message);
    form->addRow(QString(), m_includeUntracked);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    setMinimumWidth(60 * fontMetrics().averageCharWidth());

    connect(m_includeUntracked, &QCheckBox::toggled, this, &StashDialog::check);
    check();
    m_message->setFocus();
}

QString StashDialog::message() const
{
    return m_message->text().trimmed();
}

bool StashDialog::includeUntracked() const
{
    return m_includeUntracked->isChecked();
}

void StashDialog::check()
{
    const bool canStash = m_hasTracked || includeUntracked();
    m_accept->setEnabled(canStash);
    m_problem->setText(canStash         ? QString()
                           : m_hasUntracked ? i18n("Only untracked files have changed. Include them to stash them.")
                                            : i18n("There are no uncommitted changes to stash."));
    m_message->setAccessibleDescription(m_problem->text());
}
