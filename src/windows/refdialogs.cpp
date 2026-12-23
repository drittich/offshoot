#include "windows/refdialogs.h"

#include "repository/refname.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

RefNameDialog::RefNameDialog(Ref::Kind kind, const QList<Ref> &existing, QWidget *parent)
    : QDialog(parent)
    , m_kind(kind)
    , m_existing(existing)
    , m_form(new QFormLayout)
    , m_name(new QLineEdit)
    , m_problem(new QLabel)
{
    m_name->setObjectName(QStringLiteral("refName"));
    m_form->addRow(i18nc("@label:textbox", "&Name:"), m_name);

    m_problem->setObjectName(QStringLiteral("refProblem"));
    m_problem->setTextFormat(Qt::PlainText);
    m_problem->setWordWrap(true);
    // Room for two lines, so that the dialog doesn't change size while typing.
    m_problem->setMinimumHeight(2 * fontMetrics().lineSpacing());
    m_problem->setAlignment(Qt::AlignTop);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setEnabled(false);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(m_form, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    setMinimumWidth(60 * fontMetrics().averageCharWidth());

    connect(m_name, &QLineEdit::textChanged, this, &RefNameDialog::check);
    m_name->setFocus();
}

QString RefNameDialog::name() const
{
    // Spaces around a pasted name are never meant.
    return m_name->text().trimmed();
}

void RefNameDialog::setName(const QString &name)
{
    m_name->setText(name);
    m_name->selectAll();
}

QFormLayout *RefNameDialog::form() const
{
    return m_form;
}

void RefNameDialog::setAcceptText(const QString &text, const QString &icon)
{
    m_accept->setText(text);
    m_accept->setIcon(QIcon::fromTheme(icon));
}

void RefNameDialog::addCommit(const Commit &commit)
{
    const QString subject = fontMetrics().elidedText(commit.subject, Qt::ElideRight, 60 * fontMetrics().averageCharWidth());
    auto *label = new QLabel(i18nc("@info short commit hash, subject", "%1 %2", commit.shortId, subject));
    label->setTextFormat(Qt::PlainText);
    m_form->addRow(i18nc("@label", "Commit:"), label);
}

QString RefNameDialog::otherProblem() const
{
    return {};
}

void RefNameDialog::setNameNeeded(bool needed)
{
    m_nameNeeded = needed;
    m_name->setEnabled(needed);
    if (needed) {
        m_name->setFocus();
    }
    check();
}

void RefNameDialog::check()
{
    QString problem = m_nameNeeded ? refNameProblem(m_kind, name(), m_existing) : QString();
    if (problem.isEmpty()) {
        problem = otherProblem();
    }
    m_accept->setEnabled(problem.isEmpty());
    // An empty field needs no explanation.
    m_problem->setText(name().isEmpty() ? QString() : problem);
    m_name->setAccessibleDescription(m_problem->text());
}

CreateBranchDialog::CreateBranchDialog(const Commit &commit, const QList<Ref> &existing, bool canCheckOut, QWidget *parent)
    : RefNameDialog(Ref::Kind::LocalBranch, existing, parent)
{
    setObjectName(QStringLiteral("createBranchDialog"));
    setWindowTitle(i18nc("@title:window", "Create Branch"));
    setAcceptText(i18nc("@action:button", "Create"), QStringLiteral("vcs-branch"));
    addCommit(commit);
    if (canCheckOut) {
        m_checkOut = new QCheckBox(i18nc("@option:check", "&Check out the new branch"));
        m_checkOut->setObjectName(QStringLiteral("checkOut"));
        m_checkOut->setChecked(true);
        form()->addRow(QString(), m_checkOut);
    }
}

bool CreateBranchDialog::checkOut() const
{
    return m_checkOut && m_checkOut->isChecked();
}

RenameBranchDialog::RenameBranchDialog(const Ref &branch, const QList<Ref> &existing, QWidget *parent)
    : RefNameDialog(Ref::Kind::LocalBranch, existing, parent)
    , m_oldName(branch.name)
{
    setObjectName(QStringLiteral("renameBranchDialog"));
    setWindowTitle(i18nc("@title:window", "Rename Branch “%1”", branch.name));
    setAcceptText(i18nc("@action:button", "Rename"), QStringLiteral("edit-rename"));
    setName(branch.name);
}

QString RenameBranchDialog::otherProblem() const
{
    return name() == m_oldName ? i18n("Enter a new name.") : QString();
}

CreateTagDialog::CreateTagDialog(const Commit &commit, const QList<Ref> &existing, QWidget *parent)
    : RefNameDialog(Ref::Kind::Tag, existing, parent)
    , m_annotated(new QCheckBox(i18nc("@option:check", "&Annotated: also records you, the date and a message")))
    , m_message(new QPlainTextEdit)
{
    setObjectName(QStringLiteral("createTagDialog"));
    setWindowTitle(i18nc("@title:window", "Create Tag"));
    setAcceptText(i18nc("@action:button", "Create"), QStringLiteral("tag"));
    addCommit(commit);
    m_annotated->setObjectName(QStringLiteral("annotated"));
    m_message->setObjectName(QStringLiteral("tagMessage"));
    m_message->setTabChangesFocus(true);
    m_message->setEnabled(false);
    form()->addRow(QString(), m_annotated);
    form()->addRow(i18nc("@label:textbox", "&Message:"), m_message);

    connect(m_annotated, &QCheckBox::toggled, m_message, &QWidget::setEnabled);
    connect(m_annotated, &QCheckBox::toggled, this, &CreateTagDialog::check);
    connect(m_message, &QPlainTextEdit::textChanged, this, &CreateTagDialog::check);
}

QString CreateTagDialog::message() const
{
    return m_annotated->isChecked() ? m_message->toPlainText().trimmed() : QString();
}

QString CreateTagDialog::otherProblem() const
{
    return m_annotated->isChecked() && message().isEmpty() ? i18n("An annotated tag needs a message.") : QString();
}
