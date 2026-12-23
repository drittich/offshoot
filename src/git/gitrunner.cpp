#include "git/gitrunner.h"

#include "git/credentials.h"
#include "git/outputfile.h"
#include "git/transfer.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include <unistd.h>

#include <utility>
#include <vector>

/// Owns the process a read is currently running.
class Request::State
{
public:
    State() = default;
    Q_DISABLE_COPY_MOVE(State)

    ~State()
    {
        cancel();
    }

    void cancel()
    {
        m_cancelled = true;
        setProcess(nullptr);
    }

    bool isCancelled() const
    {
        return m_cancelled;
    }

    void setProcess(QProcess *process)
    {
        QProcess *old = m_process;
        m_process = process;
        if (!old) {
            return;
        }
        // This can be called from one of the old process's own signals, so it is never deleted directly.
        old->disconnect();
        if (old->state() == QProcess::NotRunning) {
            old->deleteLater();
        } else {
            QObject::connect(old, &QProcess::finished, old, &QObject::deleteLater);
            old->closeReadChannel(QProcess::StandardOutput);
            old->closeReadChannel(QProcess::StandardError);
            old->terminate();
        }
    }

private:
    QPointer<QProcess> m_process;
    bool m_cancelled = false;
};

Request::Request() = default;
Request::Request(std::shared_ptr<State> state)
    : m_state(std::move(state))
{
}
Request::Request(Request &&other) noexcept = default;

Request &Request::operator=(Request &&other) noexcept
{
    if (this != &other) {
        cancel();
        m_state = std::move(other.m_state);
    }
    return *this;
}

Request::~Request()
{
    cancel();
}

void Request::cancel()
{
    if (const auto state = std::exchange(m_state, nullptr)) {
        state->cancel();
    }
}

namespace
{
/// Finds a graphical program that asks for passwords, preferring KDE's.
QString findPasswordPrompt()
{
    if (const QString kde = QStandardPaths::findExecutable(QStringLiteral("ksshaskpass")); !kde.isEmpty()) {
        return kde;
    }
    const QString other = QStandardPaths::findExecutable(QStringLiteral("ssh-askpass"));
    return other.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("ssh-askpass"), {QStringLiteral("/usr/libexec/openssh")}) : other;
}

/// Makes git and ssh ask in a window. Git prefers GIT_ASKPASS and core.askPass, if the user has set them.
void setPasswordPrompt(QProcessEnvironment &environment)
{
    const QString variable = QStringLiteral("SSH_ASKPASS");
    if (environment.value(variable).isEmpty()) {
        if (const QString prompt = findPasswordPrompt(); !prompt.isEmpty()) {
            environment.insert(variable, prompt);
        }
    }
    environment.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
}

/// The user's environment, without inherited values that would point every command at some other repository.
QProcessEnvironment userEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const char *name : {"GIT_DIR",
                             "GIT_WORK_TREE",
                             "GIT_COMMON_DIR",
                             "GIT_INDEX_FILE",
                             "GIT_OBJECT_DIRECTORY",
                             "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                             "GIT_NAMESPACE",
                             "GIT_PREFIX",
                             "GIT_DIFF_OPTS"}) { // Would override the context that a diff asks for.
        environment.remove(QLatin1String(name));
    }
    return environment;
}

QProcessEnvironment gitEnvironment()
{
    QProcessEnvironment environment = userEnvironment();
    environment.remove(QStringLiteral("LANGUAGE"));
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    setPasswordPrompt(environment);
    // Git takes this to mean no editor at all.
    environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral(":"));
    environment.insert(QStringLiteral("GIT_SEQUENCE_EDITOR"), QStringLiteral(":"));
    // Otherwise git log writes to a pipe after every single commit.
    environment.insert(QStringLiteral("GIT_FLUSH"), QStringLiteral("0"));
    return environment;
}

/// A null-terminated array of C strings, as exec() wants it.
class StringVector
{
public:
    explicit StringVector(const QList<QByteArray> &strings)
        : m_strings(strings)
    {
        for (QByteArray &string : m_strings) {
            m_pointers.push_back(string.data());
        }
        m_pointers.push_back(nullptr);
    }
    Q_DISABLE_COPY_MOVE(StringVector)

    char *const *data() const
    {
        return m_pointers.data();
    }

private:
    QList<QByteArray> m_strings;
    std::vector<char *> m_pointers;
};

/// QProcess only takes QString arguments, which can't hold every path. This hands git the exact bytes.
void setExactArguments(QProcess *process, const QString &program, const GitArguments &arguments)
{
    QList<QByteArray> environment;
    const QStringList variables = process->processEnvironment().toStringList();
    for (const QString &variable : variables) {
        environment.append(variable.toLocal8Bit());
    }
    const auto argv = std::make_shared<StringVector>(QList<QByteArray>{"git"} + arguments);
    const auto envp = std::make_shared<StringVector>(environment);
    process->setChildProcessModifier([path = QFile::encodeName(program), argv, envp] {
        // Runs between fork and exec: only async-signal-safe calls are allowed here.
        // A new session has no terminal, so ssh and friends can't prompt on one.
        ::setsid();
        ::execve(path.constData(), argv->data(), envp->data());
        // On failure QProcess goes on to run the program itself, fails too, and reports it.
    });
}

QString displayCommand(const GitArguments &arguments)
{
    QString command = QStringLiteral("git");
    for (const QByteArray &argument : arguments) {
        command += QLatin1Char(' ') + QString::fromUtf8(argument);
    }
    return withoutCredentials(command);
}

/// Git's messages for people: progress lines as they ended up, and no credentials.
QString displayOutput(const QByteArray &output)
{
    QList<QByteArray> lines = output.split('\n');
    for (QByteArray &line : lines) {
        // Each carriage return starts the line again.
        while (line.endsWith('\r')) {
            line.chop(1);
        }
        line.remove(0, line.lastIndexOf('\r') + 1);
    }
    return withoutCredentials(QString::fromUtf8(lines.join('\n')).trimmed());
}

/// A process ready to start. It has no parent, so nothing kills it when a window closes.
QProcess *newProcess(const QString &directory, const QProcessEnvironment &environment, const GitArguments &arguments)
{
    auto *process = new QProcess;
    const QString program = QStandardPaths::findExecutable(QStringLiteral("git"));
    process->setProgram(program.isEmpty() ? QStringLiteral("git") : program);
    process->setWorkingDirectory(directory);
    process->setProcessEnvironment(environment);
    process->setStandardInputFile(QProcess::nullDevice());
    if (!program.isEmpty()) {
        setExactArguments(process, program, arguments);
    }
    return process;
}

void start(QProcess *process, const QByteArray &input)
{
    if (input.isEmpty()) {
        process->start(QIODevice::ReadOnly);
        return;
    }
    process->setStandardInputFile({}); // No longer the null device.
    process->start(QIODevice::ReadWrite);
    process->write(input);
    process->closeWriteChannel();
}

/// Calls @p finish once, whether the process ran, crashed or couldn't be started.
void reportResult(QProcess *process, const GitArguments &arguments, const GitRunner::Finished &finish)
{
    QObject::connect(process, &QProcess::finished, process, [process, arguments, finish](int exitCode, QProcess::ExitStatus status) {
        GitResult result;
        result.exitCode = status == QProcess::NormalExit ? exitCode : -1;
        QByteArray messages;
        if (process->isReadable()) { // Not if its output goes to a file.
            result.output = process->readAllStandardOutput();
            messages = process->processChannelMode() == QProcess::MergedChannels ? result.output : process->readAllStandardError();
        }
        result.error = {displayCommand(arguments), displayOutput(messages)};
        if (status == QProcess::CrashExit && result.error.output.isEmpty()) {
            result.error.output = i18n("Git stopped unexpectedly.");
        }
        finish(result);
    });

    // Queued because a process can fail to start before start() returns.
    QObject::connect(
        process,
        &QProcess::errorOccurred,
        process,
        [process, arguments, finish](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                GitResult result;
                result.error = {displayCommand(arguments), i18n("Git could not be started: %1", process->errorString())};
                finish(result);
            }
        },
        Qt::QueuedConnection);
}

/// Finds the lock file that git's messages blame. They are stable, because the locale is fixed.
QString findLockFile(const QString &output, const QString &directory)
{
    static const QRegularExpression message(QStringLiteral("Unable to create '(.+\\.lock)': File exists|could not lock config file (.+?)(?:: File exists)?$"),
                                            QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match = message.match(output);
    if (!match.hasMatch()) {
        return {};
    }
    const QString name = match.hasCaptured(2) ? match.captured(2) + QStringLiteral(".lock") : match.captured(1);
    const QString path = QDir::cleanPath(QDir(directory).absoluteFilePath(name));
    return QFile::exists(path) ? path : QString();
}
}

GitRunner::GitRunner(const QString &directory)
    : m_directory(directory)
{
}

std::shared_ptr<Request::State> GitRunner::newRequest()
{
    return std::make_shared<Request::State>();
}

void GitRunner::run(const std::shared_ptr<Request::State> &request, const GitArguments &arguments, Finished finished, Output output, const QByteArray &input) const
{
    if (request->isCancelled()) {
        return;
    }

    QProcessEnvironment environment = gitEnvironment();
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    QProcess *process = newProcess(m_directory, environment, arguments);
    const std::weak_ptr<Request::State> weakRequest = request;

    if (output) {
        QObject::connect(process, &QProcess::readyReadStandardOutput, process, [process, weakRequest, output] {
            // Holding the state keeps the process alive even if the callback drops the request.
            if (const auto active = weakRequest.lock(); active && !active->isCancelled()) {
                output(process->readAllStandardOutput());
            }
        });
    }

    reportResult(process, arguments, [weakRequest, finished](const GitResult &result) {
        if (const auto active = weakRequest.lock(); active && !active->isCancelled()) {
            active->setProcess(nullptr);
            finished(result);
        }
    });

    request->setProcess(process);
    start(process, input);
}

void GitRunner::runChange(const GitArguments &arguments, Finished finished, const QByteArray &input) const
{
    QProcess *process = newProcess(m_directory, gitEnvironment(), arguments);
    process->setProcessChannelMode(QProcess::MergedChannels);
    reportResult(process, arguments, [process, finished, directory = m_directory](GitResult result) {
        process->deleteLater();
        if (!result.ok()) {
            result.error.lockFile = findLockFile(result.error.output, directory);
        }
        finished(result);
    });
    start(process, input);
}

void GitRunner::runTransfer(const std::shared_ptr<Transfer> &transfer, const GitArguments &arguments, Finished finished) const
{
    if (transfer->isCancelled()) {
        QTimer::singleShot(0, transfer.get(), [transfer, arguments, finished] {
            GitResult result;
            result.error = {displayCommand(arguments), i18n("Cancelled.")};
            finished(result);
        });
        return;
    }

    QProcess *process = newProcess(m_directory, gitEnvironment(), arguments);
    process->setProcessChannelMode(QProcess::MergedChannels);
    const auto output = std::make_shared<QByteArray>();
    QObject::connect(process, &QProcess::readyReadStandardOutput, process, [process, transfer, output] {
        const QByteArray added = process->readAllStandardOutput();
        *output += added;
        transfer->receive(added);
    });
    reportResult(process, arguments, [process, transfer, output, finished, directory = m_directory](GitResult result) {
        process->deleteLater();
        transfer->setProcess(nullptr);
        if (!output->isEmpty()) {
            result.output = *output;
            result.error.output = displayOutput(*output);
        }
        if (!result.ok()) {
            result.error.lockFile = findLockFile(result.error.output, directory);
        }
        finished(result);
    });
    transfer->setProcess(process);
    Q_EMIT transfer->commandStarted(displayCommand(arguments));
    process->start(QIODevice::ReadOnly);
}

void GitRunner::runTool(const GitArguments &arguments, Finished finished) const
{
    QProcessEnvironment environment = userEnvironment();
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    QProcess *process = newProcess(m_directory, environment, arguments);
    const auto output = std::make_shared<OutputFile>();
    reportResult(process, arguments, [process, output, finished](GitResult result) {
        process->deleteLater();
        if (result.exitCode != 0 && result.error.output.isEmpty()) {
            result.error.output = displayOutput(output->read());
        }
        finished(result);
    });
    output->start(process);
}
