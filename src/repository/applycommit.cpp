#include "repository/applystep.h"

ApplyStep::ApplyStep(const GitRunner &git, const QByteArray &command, const Repository::Callback<ApplyResult> &done)
    : m_git(git)
    , m_command(command)
    , m_done(done)
{
}

void ApplyStep::start(const GitArguments &arguments) const
{
    if (m_command == "cherry-pick") {
        run(arguments, [step = *this](const GitError &error) {
            step.examineStop([step] { step.skip(); }, [step, error] { step.fail(error); });
        });
        return;
    }
    // If something is staged, Git refuses to start, and what is staged then must not be mistaken for the revert's.
    m_git.runChange({"diff-index", "--cached", "--quiet", "--ignore-submodules=none", "HEAD", "--"}, [arguments, step = *this](const GitResult &staged) {
        step.m_git.runChange(arguments, [step, nothingWasStaged = staged.ok()](const GitResult &result) {
            // In older versions of Git, such as 2.47, it is 128 if the commit failed, but also if Git refused to start.
            constexpr int fatal = 128;
            if (result.ok()) {
                step.m_done(step.m_result);
            } else if (nothingWasStaged && (result.exitCode == 1 || result.exitCode == fatal)) {
                step.undoRevert(result.error, result.exitCode == 1);
            } else {
                step.fail(result.error);
            }
        });
    });
}

void ApplyStep::undoRevert(const GitError &error, bool canBeEmpty) const
{
    // Without conflicts, a revert of a single commit isn't unfinished to Git, so there is nothing to skip or abort.
    // This removes the message it prepared, and the staged changes if they couldn't be committed. Git started only
    // because nothing was staged, and unstaged changes are kept.
    const auto undo = [step = *this](const std::function<void()> &then) {
        step.m_git.runChange({"reset", "--quiet", "--merge", "--no-recurse-submodules", "HEAD", "--"}, [step, then](const GitResult &reset) {
            if (reset.ok()) {
                then();
            } else {
                step.fail(reset.error);
            }
        });
    };
    examineStop(
        [step = *this, undo, error, canBeEmpty] {
            if (!canBeEmpty) {
                step.fail(error); // Git did nothing.
                return;
            }
            undo([step] {
                ApplyResult result = step.m_result;
                ++result.emptyCommits;
                step.m_done(result);
            });
        },
        [step = *this, undo, error] {
            step.m_git.runChange({"rev-parse", "--verify", "--quiet", "REVERT_HEAD"}, [step, undo, error](const GitResult &unfinished) {
                if (unfinished.ok()) {
                    // Git resolved conflicts as it did before (rerere), and leaves the result to be checked.
                    step.fail(error);
                } else {
                    undo([step, error] { step.fail(error); });
                }
            });
        });
}

void ApplyStep::goOn(const QByteArray &option) const
{
    run({m_command, option}, [step = *this](const GitError &error) {
        step.examineStop([step] { step.skip(); }, [step, error] { step.fail(error); });
    });
}

void ApplyStep::skip() const
{
    ApplyStep next = *this;
    ++next.m_result.emptyCommits;
    next.goOn("--skip");
}

void ApplyStep::run(const GitArguments &arguments, const std::function<void(const GitError &)> &stopped) const
{
    m_git.runChange(arguments, [stopped, step = *this](const GitResult &result) {
        if (result.ok()) {
            step.m_done(step.m_result);
        } else if (result.exitCode == 1) {
            stopped(result.error);
        } else {
            step.fail(result.error);
        }
    });
}

void ApplyStep::examineStop(const std::function<void()> &isEmpty, const std::function<void()> &failed) const
{
    m_git.runChange({"ls-files", "-z", "--unmerged"}, [=, step = *this](const GitResult &unmerged) {
        if (!unmerged.ok()) {
            step.fail(unmerged.error);
            return;
        }
        if (!unmerged.output.isEmpty()) {
            ApplyResult result = step.m_result;
            result.hasConflicts = true;
            step.m_done(result);
            return;
        }
        step.m_git.runChange({"diff-index", "--cached", "--quiet", "--ignore-submodules=none", "HEAD", "--"}, [=](const GitResult &staged) {
            // Exit code 1 means that there are differences.
            if (staged.ok()) {
                isEmpty();
            } else if (staged.exitCode == 1) {
                failed();
            } else {
                step.fail(staged.error);
            }
        });
    });
}

void ApplyStep::fail(const GitError &error) const
{
    m_done(std::unexpected(error));
}

void Repository::applyCommit(ApplyMode mode, const QString &commit, int mainline, const Head &head, Callback<ApplyResult> done) const
{
    const QByteArray command = mode == ApplyMode::Revert ? "revert" : "cherry-pick";
    GitArguments arguments{command};
    if (mode == ApplyMode::Revert) {
        arguments << "--no-edit";
    }
    if (mainline > 0) {
        arguments << "--mainline=" + QByteArray::number(mainline);
    }
    arguments << commit.toLatin1();
    unlessOperationUnfinished(failureOnly(done), [=, repository = *this] {
        repository.unlessHeadChanged(head, failureOnly(done), [=] {
            ApplyStep(repository.m_git, command, done).start(arguments);
        });
    });
}
