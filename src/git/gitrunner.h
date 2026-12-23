#pragma once

#include "git/request.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <functional>
#include <memory>

/// Arguments are bytes because paths need not be valid UTF-8.
using GitArguments = QList<QByteArray>;

/// What to tell the user about a Git command that failed.
struct GitError {
    QString command;
    QString output;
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
 * Git gets its arguments as a list without a shell, a fixed locale, no terminal, no prompts and no
 * optional locks. Copies are cheap, and a run outlives the runner that started it.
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
     * Runs one command as part of @p request. The callbacks never run before this returns, nor after
     * the Request is dropped. To run a command after another, call this from @p finished with the same
     * request. Pass @p output to stream standard output as it arrives.
     *
     * Callbacks must not own the request; capture a std::weak_ptr to continue it.
     */
    void run(const std::shared_ptr<Request::State> &request, const GitArguments &arguments, Finished finished, Output output = {}) const;

private:
    QString m_directory;
};
