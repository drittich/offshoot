#include "windows/actionrunner.h"

#include "app/commandregistry.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QDialog>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

ActionRunner::ActionRunner(MainWindow *window)
    : QObject(window)
    , m_window(window)
{
    connect(window, &MainWindow::repositoryChanged, this, [this] {
        m_preparing.cancel();
        setPreparing(false);
    });
}

bool ActionRunner::isRunning() const
{
    return m_isRunning;
}

void ActionRunner::run(const QString &failure, const Change &change, QWidget *origin)
{
    if (!canStart(failure)) {
        return;
    }
    m_isRunning = true;
    m_window->commands()->setChangesAllowed(false);
    // The change goes on even if the window is gone by then.
    change(*openRepository(), [self = QPointer(this), failure, origin = QPointer(origin)](const std::expected<void, GitError> &result) {
        if (!self) {
            return;
        }
        self->m_isRunning = false;
        self->m_window->commands()->setChangesAllowed(true);
        self->m_window->refresh();
        if (!result) {
            self->showFailure(failure, result.error(), origin);
        }
        Q_EMIT self->finished(result.has_value());
    });
}

std::shared_ptr<Repository> ActionRunner::openRepository() const
{
    return m_window->repository();
}

/// Commands are disabled while this is false, so it is a safeguard rather than something users should meet.
bool ActionRunner::canStart(const QString &failure)
{
    if (m_isRunning || m_isPreparing) {
        showFailure(failure, {.command = {}, .output = i18n("Another command is still running.")});
        return false;
    }
    return openRepository() != nullptr;
}

void ActionRunner::setPreparing(bool preparing)
{
    m_isPreparing = preparing;
    m_window->commands()->setChangesAllowed(!m_isPreparing && !m_isRunning);
}

void ActionRunner::showFailure(const QString &failure, const GitError &error, QWidget *origin)
{
    auto *dialog = new QDialog(origin ? origin : m_window);
    dialog->setObjectName(QStringLiteral("failureDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18nc("@title:window", "Command Failed"));

    QString text = failure;
    if (!error.lockFile.isEmpty()) {
        text += QStringLiteral("\n\n")
            + i18n("This lock file exists:\n%1\n\nAnother Git command may be using the repository. If you are sure that none is, the file was left "
                   "behind by one that was interrupted, and you can delete it yourself.",
                   error.lockFile);
    }
    auto *message = new QLabel(text);
    message->setObjectName(QStringLiteral("failureMessage"));
    message->setTextFormat(Qt::PlainText);
    message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    message->setWordWrap(true);

    auto *output = new QPlainTextEdit(error.command.isEmpty() ? error.output : error.command + QStringLiteral("\n\n") + error.output);
    output->setObjectName(QStringLiteral("failureOutput"));
    output->setAccessibleName(i18n("Git command and its output"));
    output->setReadOnly(true);
    output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

    auto *layout = new QVBoxLayout(dialog);
    layout->addWidget(message);
    layout->addWidget(output, 1);
    layout->addWidget(buttons);
    dialog->resize(700, 350);
    buttons->button(QDialogButtonBox::Close)->setFocus();
    dialog->open();
}
