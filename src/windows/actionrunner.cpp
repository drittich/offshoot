#include "windows/actionrunner.h"

#include "app/commandregistry.h"
#include "git/transfer.h"
#include "views/fixedfont.h"
#include "windows/mainwindow.h"
#include "windows/transferdialog.h"
#include "windows/windowsizes.h"

#include <KLocalizedString>

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QVBoxLayout>

#include <utility>

ActionRunner::ActionRunner(MainWindow *window)
    : QObject(window)
    , m_window(window)
{
    connect(window, &MainWindow::repositoryChanged, this, [this] {
        m_preparing.cancel();
        setPreparing(false);
        stopExpecting();
    });
}

ActionRunner::~ActionRunner()
{
    // Without the window, nobody could stop a network command that hangs. Other changes run to their end.
    cancel();
}

bool ActionRunner::isRunning() const
{
    return m_isRunning || m_expectsNext;
}

void ActionRunner::expectNext()
{
    m_expectsNext = true;
}

void ActionRunner::stopExpecting()
{
    if (std::exchange(m_expectsNext, false) && !m_isRunning) {
        Q_EMIT nextHeldUp();
    }
}

void ActionRunner::run(const QString &failure, const Change &change, QWidget *origin)
{
    start(failure, change, origin, {});
}

void ActionRunner::start(const QString &failure, const Change &change, QWidget *origin, const Advise &advise)
{
    if (!canStart(failure)) {
        return;
    }
    m_isRunning = true;
    m_expectsNext = false;
    m_window->commands()->setChangesAllowed(false);
    // The change goes on even if the window is gone by then.
    change(*openRepository(), [self = QPointer(this), failure, origin = QPointer(origin), advise](const std::expected<void, GitError> &result) {
        if (!self) {
            return;
        }
        self->m_isRunning = false;
        self->m_expectsNext = self->m_expectsNext && result;
        const std::shared_ptr<Transfer> transfer = std::exchange(self->m_transfer, nullptr);
        const bool cancelled = !result && transfer && transfer->isCancelled();
        self->m_window->commands()->setChangesAllowed(true);
        self->m_window->refresh();
        if (!result && !cancelled) {
            self->showFailure(failure, result.error(), origin, advise ? advise() : FailureAdvice{});
        }
        Q_EMIT self->finished(result.has_value(), cancelled);
    });
}

void ActionRunner::runNetwork(const QString &title, const QString &failure, const NetworkChange &change, const Advise &advise)
{
    if (!canStart(failure)) {
        return;
    }
    m_transfer = std::make_shared<Transfer>();
    auto *dialog = new TransferDialog(title, m_transfer, m_window);
    connect(this, &ActionRunner::finished, dialog, [dialog] {
        dialog->hide();
        dialog->deleteLater();
    });
    dialog->show();
    const Change run = [change, transfer = m_transfer](const Repository &repository, const auto &done) {
        change(repository, transfer, done);
    };
    start(failure, run, nullptr, advise);
}

bool ActionRunner::canCancel() const
{
    return m_transfer && !m_transfer->isCancelled();
}

void ActionRunner::cancel()
{
    if (m_transfer) {
        m_transfer->cancel();
    }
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

void ActionRunner::showFailure(const QString &failure, const GitError &error, QWidget *origin, const FailureAdvice &advice)
{
    auto *dialog = new QDialog(origin ? origin : m_window);
    dialog->setObjectName(QStringLiteral("failureDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(i18nc("@title:window", "Command Failed"));

    QString text = failure;
    if (!advice.text.isEmpty()) {
        text += QStringLiteral("\n\n") + advice.text;
    }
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
    useFixedFont(output);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    if (!advice.button.isEmpty()) {
        QPushButton *remedy = buttons->addButton(advice.button, QDialogButtonBox::AcceptRole);
        remedy->setObjectName(QStringLiteral("failureRemedy"));
        remedy->setIcon(QIcon::fromTheme(advice.icon));
        connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
        // The advice is about the repository that is open now.
        connect(dialog, &QDialog::accepted, m_window, [this, run = advice.run, repository = openRepository()] {
            if (repository == openRepository()) {
                run();
            }
        });
    }

    auto *layout = new QVBoxLayout(dialog);
    layout->addWidget(message);
    layout->addWidget(output, 1);
    layout->addWidget(buttons);
    resizeToText(dialog, 88, 19);
    keepContentsVisible(dialog);
    buttons->button(QDialogButtonBox::Close)->setFocus();
    dialog->open();
}
