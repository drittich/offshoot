#include "repository/repository.h"

#include <KLocalizedString>

#include <filesystem>
#include <system_error>

namespace
{
/// Whether Git has made a worktree in the folder.
bool isWorktree(const QByteArray &path)
{
    std::error_code error;
    return std::filesystem::exists(std::filesystem::path(path.toStdString()) / ".git", error);
}

/// Every option is explicit, because the user's configuration could otherwise add an upstream or choose another branch.
GitArguments addArguments(const QByteArray &path, const CheckoutTarget &target)
{
    GitArguments arguments{"worktree", "add", "--no-guess-remote"};
    if (!target.newBranch.isEmpty()) {
        const bool tracks = !target.upstream.isEmpty();
        arguments << (tracks ? "--track" : "--no-track") << "-b" << target.newBranch.toUtf8();
        return arguments << "--" << path << (tracks ? target.upstream : target.commit.toLatin1());
    }
    if (!target.branch.isEmpty()) {
        // It has to be the short name: with the full one, Git detaches HEAD.
        return arguments << "--" << path << target.branch.sliced(qstrlen("refs/heads/"));
    }
    return arguments << "--detach" << "--" << path << target.commit.toLatin1();
}
}

void Repository::createWorktree(const QByteArray &path, const CheckoutTarget &target, Callback<Worktree> done) const
{
    const bool createsBranch = !target.newBranch.isEmpty();
    const QByteArray branch = createsBranch ? "refs/heads/" + target.newBranch.toUtf8() : target.branch;

    const auto add = [=, git = m_git](bool branchExisted) {
        const bool worktreeExisted = isWorktree(path);
        git.runChange(addArguments(path, target), [=](const GitResult &result) {
            if (result.ok()) {
                done(Worktree{.path = path, .branch = branch});
                return;
            }
            GitError error = result.error;
            if (!worktreeExisted && isWorktree(path)) {
                // The hook that runs after the checkout can be all that failed.
                error.output += QStringLiteral("\n\n") + i18n("The worktree was created nevertheless. You can open it from the left panel.");
                done(std::unexpected(error));
                return;
            }
            if (!createsBranch || branchExisted) {
                done(std::unexpected(error));
                return;
            }
            // Git creates the branch first, and keeps it if it then can't create the worktree.
            git.runChange({"rev-parse", "--verify", "--quiet", branch}, [=](const GitResult &left) mutable {
                if (left.ok()) {
                    error.output += QStringLiteral("\n\n")
                        + i18n("There is no new worktree, but the new branch “%1” was created and still exists. You can use it for another try, or delete it.",
                               target.newBranch);
                }
                done(std::unexpected(error));
            });
        });
    };

    if (branch.isEmpty()) {
        add(false);
        return;
    }
    m_git.runChange({"rev-parse", "--verify", branch}, [=](const GitResult &result) {
        if (!createsBranch && !result.ok()) {
            // The branch is gone, and Git would use a tag or remote branch of that name instead.
            done(std::unexpected(result.error));
        } else {
            add(result.ok());
        }
    });
}
