#include "views/gotocommitdialog.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

GoToCommitDialog::GoToCommitDialog(const std::shared_ptr<Repository> &repository, QWidget *parent)
    : QDialog(parent)
    , m_repository(repository)
    , m_text(new QLineEdit)
    , m_problem(new QLabel)
{
    setObjectName(QStringLiteral("goToCommitDialog"));
    setWindowTitle(i18nc("@title:window", "Go to Commit"));

    auto *label = new QLabel(i18nc("@label:textbox", "&SHA, branch or tag:"));
    label->setBuddy(m_text);
    m_text->setObjectName(QStringLiteral("goToCommitText"));
    m_problem->setObjectName(QStringLiteral("goToCommitProblem"));
    m_problem->setTextFormat(Qt::PlainText);
    m_problem->setWordWrap(true);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_go = buttons->button(QDialogButtonBox::Ok);
    m_go->setText(i18nc("@action:button", "Go"));
    m_go->setEnabled(false);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(label);
    layout->addWidget(m_text);
    layout->addWidget(m_problem);
    layout->addStretch();
    layout->addWidget(buttons);
    // Two lines are kept free for a problem, so that the dialog doesn't change size.
    m_problem->setMinimumHeight(2 * fontMetrics().lineSpacing());
    m_problem->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    resize(70 * fontMetrics().averageCharWidth(), sizeHint().height());

    connect(m_text, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_finding.cancel();
        m_problem->clear();
        m_go->setEnabled(!text.trimmed().isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &GoToCommitDialog::find);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void GoToCommitDialog::find()
{
    const QString text = m_text->text().trimmed();
    m_finding = m_repository->findCommit(text, [this, text](const std::expected<CommitMatch, GitError> &result) {
        if (!result) {
            showProblem(result.error().output);
        } else if (result->isAmbiguous) {
            showProblem(i18n("“%1” is the start of more than one SHA. Enter more of it.", text));
        } else if (result->id.isEmpty()) {
            showProblem(i18n("“%1” is not a commit, branch or tag in this repository.", text));
        } else {
            const QString id = result->id;
            accept();
            Q_EMIT commitFound(id);
        }
    });
}

void GoToCommitDialog::showProblem(const QString &text)
{
    m_problem->setText(text);
    m_text->selectAll();
}
