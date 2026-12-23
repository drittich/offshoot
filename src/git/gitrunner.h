#pragma once

#include "git/request.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>
#include <memory>

class Transfer;

/// Arguments are bytes because paths need not be valid UTF-8.
using GitArguments = QList<QByteArray>;

/// What to tell the user about a Git command that failed.
///
/// Neither text contains the credentials of any address.
struct GitError {
    QString command;
    QString output;
    /// The absolute path of the existing lock file that stopped the command, if that was the reason.
    QString lockFile = {};

    /// For something that the app found itself, without a command that failed.
    static GitError because(const QString &reason)
    {
        return {.command = {}, .output = reason};
    }
};

struct GitResult {
    /// Git's exit code, or -1 if it could not be started or crashed.
    int exitCode = -1;
    /// Standard output. Empty when it was streamed to an output callback.
    QByteArray output;
    /// The command and its error output, for reporting a failure.
    GitError error;

    bool ok() const
    {
        return exitCode == 0;
    }
};

/**
 * Runs git asynchronously in one directory. Only the repository module uses this.
 *
 * Git gets its arguments as a list without a shell, a fixed locale, no terminal and no editor. It asks
 * for passwords in a window. Copies are cheap, and a run outlives the runner that started it.
 */
class GitRunner
{
public:
    using Finished = std::function<void(const GitResult &)>;
    using Output = std::function<void(const QByteArray &)>;

    explicit GitRunner(const QString &directory);

    /// Creates the state shared by the consecutive commands of one read.
    static std::shared_ptr<Request::State> newRequest();

    /**
     * Runs one command that only reads, as part of @p request, without taking optional locks. The callbacks never run before this returns, nor after
     * the Request is dropped. To run a command after another, call this from @p finished with the same
     * request. Pass @p output to stream standard output as it arrives. @p input becomes git's standard input.
     *
     * Callbacks must not own the request; capture a std::weak_ptr to continue it.
     */
    void run(const std::shared_ptr<Request::State> &request, const GitArguments &arguments, Finished finished, Output output = {}, const QByteArray &input = {}) const;

    /**
     * Runs one command that changes the repository. There is no Request, because nothing may stop such a
     * command halfway: it runs to its end and @p finished is always called, but never before this returns.
     * The error's output is everything git and its hooks printed. @p input becomes git's standard input.
     */
    void runChange(const GitArguments &arguments, Finished finished, const QByteArray &input = {}) const;

    /**
     * Runs one command that uses the network, as part of @p transfer, which shows its output and can cancel it. In every other way it is like
     * runChange(). Never use it for a command that must not stop halfway, such as one that updates the working tree.
     */
    void runTransfer(const std::shared_ptr<Transfer> &transfer, const GitArguments &arguments, Finished finished) const;

    /**
     * Runs one command that opens a program for the user, such as "git difftool". It goes on even after the app has ended. Unlike
     * the others, it runs in the user's own language, since the program inherits that. The error's output is the start of
     * everything the program and git printed.
     */
    void runTool(const GitArguments &arguments, Finished finished) const;

private:
    QString m_directory;
};
