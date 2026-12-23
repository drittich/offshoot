#include "git/gitrunner.h"

#include <KLocalizedString>

#include <QFile>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>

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
QProcessEnvironment gitEnvironment()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // Inherited values would point every command at some other repository.
    for (const char *name : {"GIT_DIR",
                             "GIT_WORK_TREE",
                             "GIT_COMMON_DIR",
                             "GIT_INDEX_FILE",
                             "GIT_OBJECT_DIRECTORY",
                             "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                             "GIT_NAMESPACE",
                             "GIT_PREFIX",
                             "LANGUAGE"}) {
        environment.remove(QLatin1String(name));
    }
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    environment.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    environment.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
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
    return command;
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

void GitRunner::run(const std::shared_ptr<Request::State> &request, const GitArguments &arguments, Finished finished, Output output) const
{
    if (request->isCancelled()) {
        return;
    }

    auto *process = new QProcess;
    const QString program = QStandardPaths::findExecutable(QStringLiteral("git"));
    process->setProgram(program.isEmpty() ? QStringLiteral("git") : program);
    process->setWorkingDirectory(m_directory);
    process->setProcessEnvironment(gitEnvironment());
    process->setStandardInputFile(QProcess::nullDevice());
    if (!program.isEmpty()) {
        setExactArguments(process, program, arguments);
    }

    const std::weak_ptr<Request::State> weakRequest = request;

    if (output) {
        QObject::connect(process, &QProcess::readyReadStandardOutput, process, [process, weakRequest, output] {
            // Holding the state keeps the process alive even if the callback drops the request.
            if (const auto active = weakRequest.lock(); active && !active->isCancelled()) {
                output(process->readAllStandardOutput());
            }
        });
    }

    const auto finish = [weakRequest, finished](const GitResult &result) {
        if (const auto active = weakRequest.lock(); active && !active->isCancelled()) {
            active->setProcess(nullptr);
            finished(result);
        }
    };

    QObject::connect(process, &QProcess::finished, process, [process, arguments, finish](int exitCode, QProcess::ExitStatus status) {
        GitResult result;
        result.exitCode = status == QProcess::NormalExit ? exitCode : -1;
        result.output = process->readAllStandardOutput();
        result.error = {displayCommand(arguments), QString::fromUtf8(process->readAllStandardError()).trimmed()};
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

    request->setProcess(process);
    process->start(QIODevice::ReadOnly);
}
