#pragma once

#include "repository/repository.h"

/**
 * Runs one step of "git cherry-pick" or "git revert": the first, --continue or --skip. Finds out how it ended, and skips
 * commits that turn out to change nothing, where Git would otherwise stop.
 */
class ApplyStep
{
public:
    /// @p command is "cherry-pick" or "revert".
    ApplyStep(const GitRunner &git, const QByteArray &command, const Repository::Callback<ApplyResult> &done);

    /// Starts with a single commit.
    void start(const GitArguments &arguments) const;
    /// Goes on with an operation that Git knows is unfinished.
    void goOn(const QByteArray &option) const;

private:
    /// Leaves out a commit that has nothing to change.
    void skip() const;
    /// Runs git, and calls @p stopped with the error if its exit code is 1. That has several possible reasons.
    void run(const GitArguments &arguments, const std::function<void(const GitError &)> &stopped) const;
    /// Puts everything back after a revert that failed. @p canBeEmpty says whether the reason may be that it changes nothing.
    void undoRevert(const GitError &error, bool canBeEmpty) const;
    /// Calls @p isEmpty if the commit has nothing to change, and @p failed if something else than conflicts stopped it.
    void examineStop(const std::function<void()> &isEmpty, const std::function<void()> &failed) const;
    void fail(const GitError &error) const;

    GitRunner m_git;
    QByteArray m_command;
    Repository::Callback<ApplyResult> m_done;
    ApplyResult m_result;
};
