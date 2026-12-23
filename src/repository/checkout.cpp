#include "repository/checkout.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

#include <algorithm>
#include <utility>

namespace
{
GitArguments switchArguments(const CheckoutTarget &target)
{
    // Without the first option, Git silently overwrites ignored files, even when asked to keep changes.
    GitArguments arguments{"switch", "--no-overwrite-ignore", "--no-guess"};
    if (!target.newBranch.isEmpty()) {
        if (target.upstream.isEmpty()) {
            arguments << "--no-track" << "--create" << target.newBranch.toUtf8() << target.commit.toLatin1();
        } else {
            arguments << "--track=direct" << "--create" << target.newBranch.toUtf8() << target.upstream;
        }
    } else if (!target.branch.isEmpty()) {
        arguments << target.branch.sliced(qstrlen("refs/heads/"));
    } else {
        arguments << "--detach" << target.commit.toLatin1();
    }
    return arguments;
}

/// Whether an operation is under way that a checkout can't go together with, and a stash would even cancel.
bool isOperationUnfinished(const QString &gitDirectory)
{
    return std::ranges::any_of(
        std::initializer_list<const char *>{"MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge", "rebase-apply"},
        [directory = QDir(gitDirectory)](const char *name) {
            return directory.exists(QLatin1String(name));
        });
}

/**
 * Stashes the changes, switches, and puts the changes back if that fails. Each step starts the next.
 *
 * Git's exit code doesn't say whether anything was stashed, nor whether a failed switch came to nothing:
 * the hook that runs after switching can fail too. So the steps compare the stash and HEAD instead.
 */
class StashAndSwitch : public std::enable_shared_from_this<StashAndSwitch>
{
public:
    StashAndSwitch(const GitRunner &git, const CheckoutTarget &target, const QString &message, Repository::Callback<void> done)
        : m_git(git)
        , m_target(target)
        , m_message(message)
        , m_done(std::move(done))
    {
    }

    void start()
    {
        read(headArguments, [this](const QByteArray &head) {
            m_head = head;
            read(stashArguments, [this](const QByteArray &stash) {
                m_oldStash = stash;
                push();
            });
        });
    }

private:
    inline static const GitArguments headArguments{"rev-parse", "HEAD", "--symbolic-full-name", "HEAD"};
    /// Prints nothing if there is no stash.
    inline static const GitArguments stashArguments{"rev-parse", "--verify", "--quiet", "refs/stash"};

    void read(const GitArguments &arguments, const std::function<void(const QByteArray &)> &then)
    {
        m_git.runChange(arguments, [self = shared_from_this(), then](const GitResult &result) {
            then(result.output);
        });
    }

    void push()
    {
        m_git.runChange({"stash", "push", "--message=" + m_message.toUtf8()}, [self = shared_from_this()](const GitResult &result) {
            if (result.ok()) {
                self->read(stashArguments, [self](const QByteArray &stash) {
                    self->m_stash = stash;
                    self->switchBranch();
                });
            } else {
                self->m_done(std::unexpected(result.error));
            }
        });
    }

    void switchBranch()
    {
        m_git.runChange(switchArguments(m_target), [self = shared_from_this()](const GitResult &result) {
            if (result.ok()) {
                self->m_done({});
                return;
            }
            self->m_error = result.error;
            if (self->m_stash == self->m_oldStash) {
                self->m_done(std::unexpected(result.error)); // There was nothing to stash.
                return;
            }
            self->read(headArguments, [self](const QByteArray &head) {
                self->read(stashArguments, [self, head](const QByteArray &stash) {
                    if (head == self->m_head && stash == self->m_stash) {
                        self->restore();
                    } else {
                        self->reportStash();
                    }
                });
            });
        });
    }

    void restore()
    {
        m_git.runChange({"stash", "pop", "--index"}, [self = shared_from_this()](const GitResult &result) {
            if (result.ok()) {
                self->m_error.output += QStringLiteral("\n\n") + i18n("Your changes were taken out of the stash again.");
                self->m_done(std::unexpected(self->m_error));
            } else {
                self->m_error.output += QStringLiteral("\n\n") + result.error.command + QLatin1Char('\n') + result.error.output;
                self->reportStash();
            }
        });
    }

    void reportStash()
    {
        m_error.output += QStringLiteral("\n\n") + i18n("Your changes are safe in the stash, as stash@{0}: %1", m_message);
        m_done(std::unexpected(m_error));
    }

    GitRunner m_git;
    CheckoutTarget m_target;
    QString m_message;
    Repository::Callback<void> m_done;
    QByteArray m_head;
    QByteArray m_oldStash;
    QByteArray m_stash;
    GitError m_error;
};
}

QList<ChangedFile> WorkingTreeStatus::tracked() const
{
    QList<ChangedFile> files = staged;
    for (const ChangedFile &file : unstaged) {
        if (file.status != ChangedFile::Status::Untracked && !std::ranges::contains(staged, file.path, &ChangedFile::path)) {
            files.append(file);
        }
    }
    return files;
}

void Repository::unlessOperationUnfinished(Callback<void> done, const std::function<void()> &then) const
{
    m_git.runChange({"rev-parse", "--absolute-git-dir"}, [done, then](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (isOperationUnfinished(QFile::decodeName(result.output.chopped(1)))) {
            done(std::unexpected(GitError{
                .command = {},
                .output = i18n("A merge, rebase, cherry-pick or revert is unfinished in this working tree. Finish or abort it first."),
            }));
        } else {
            then();
        }
    });
}

void Repository::checkOut(const CheckoutTarget &target, Callback<void> done) const
{
    unlessOperationUnfinished(done, [target, done, repository = *this] {
        repository.change(switchArguments(target), done);
    });
}

void Repository::stashAndCheckOut(const CheckoutTarget &target, const QString &message, Callback<void> done) const
{
    unlessOperationUnfinished(done, [target, message, done, git = m_git] {
        std::make_shared<StashAndSwitch>(git, target, message, done)->start();
    });
}

void Repository::discardAndCheckOut(const CheckoutTarget &target, const QList<ChangedFile> &discarded, Callback<void> done) const
{
    unlessOperationUnfinished(done, [target, discarded, done, repository = *this] {
        // The callback owns the request, so that nothing can stop this read halfway through the change.
        const auto reading = std::make_shared<Request>();
        *reading = repository.loadStatus([=](const std::expected<WorkingTreeStatus, GitError> &status) {
            reading->cancel();
            if (!status) {
                done(std::unexpected(status.error()));
                return;
            }
            QStringList unconfirmed;
            for (const ChangedFile &file : status->tracked()) {
                if (!std::ranges::contains(discarded, file.path, &ChangedFile::path)) {
                    unconfirmed << QString::fromUtf8(file.path);
                }
            }
            if (!unconfirmed.isEmpty()) {
                done(std::unexpected(GitError{
                    .command = {},
                    .output = i18n("These files have changed since the confirmation was shown, so nothing was discarded:\n%1",
                                   unconfirmed.join(QLatin1Char('\n'))),
                }));
                return;
            }
            GitArguments arguments = switchArguments(target);
            // Git still refuses if this would overwrite an untracked file.
            arguments.insert(1, "--discard-changes");
            repository.change(arguments, done);
        });
    });
}

Request Repository::loadWorktreeOf(const Ref &branch, Callback<QString> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"worktree", "list", "--porcelain", "-z"}, [branch, done, root = m_root](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        QString path;
        const QList<QByteArray> lines = result.output.split('\0');
        for (const QByteArray &line : lines) {
            if (line.startsWith("worktree ")) {
                path = QFile::decodeName(line.sliced(qstrlen("worktree ")));
            } else if (line == "branch " + branch.fullName && path != root) {
                done(path);
                return;
            }
        }
        done(QString());
    });
    return Request(request);
}
