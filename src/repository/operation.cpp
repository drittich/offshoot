#include "repository/applystep.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>
#include <QRegularExpression>

#include <algorithm>
#include <tuple>

namespace
{
QByteArray firstLine(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readLine().trimmed() : QByteArray();
}

/// The commit that a squash merge brought in, from the message it prepared. Empty if there is none.
QString squashedCommit(const QDir &gitDirectory)
{
    QFile file(gitDirectory.filePath(QStringLiteral("SQUASH_MSG")));
    if (file.open(QIODevice::ReadOnly)) {
        while (!file.atEnd()) {
            // Git puts the newest commit first.
            static const QRegularExpression start(QStringLiteral("^commit ([0-9a-f]{40,64})$"));
            if (const auto match = start.match(QString::fromUtf8(file.readLine()).trimmed()); match.hasMatch()) {
                return match.captured(1);
            }
        }
    }
    return {};
}

/// Finds the newest stash in which a file became the blob @p id, and returns its message. @p output has a NUL before each
/// stash, then its message and the --raw description of its files.
QString stashWith(const QByteArray &id, const QByteArray &output)
{
    const QList<QByteArray> stashes = output.split('\0');
    for (const QByteArray &stash : stashes) {
        const QList<QByteArray> lines = stash.split('\n');
        const bool matches = std::ranges::any_of(lines.cbegin() + 1, lines.cend(), [&id](const QByteArray &line) {
            // ":<old mode> <new mode> <old id> <new id> <status>"
            return line.startsWith(':') && line.split(' ').value(3) == id;
        });
        if (matches) {
            return QString::fromUtf8(lines.first()).trimmed();
        }
    }
    return {};
}

/// Lists the refs that identify() needs, which needn't be files.
const GitArguments readRefs{"for-each-ref", "--include-root-refs", "--format=%(refname) %(objectname)", "HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "REBASE_HEAD"};

/// "topic" for "refs/heads/topic", "origin/topic" for "refs/remotes/origin/topic".
QString shortName(const QByteArray &fullName)
{
    return QString::fromUtf8(fullName.sliced(fullName.indexOf('/', qstrlen("refs/")) + 1));
}

/// Sets the kind and the commits, as far as files say. @p refs is the output of readRefs.
void identify(Operation &operation, const QDir &gitDirectory, const QByteArray &refs)
{
    const auto commitOf = [&refs](const QByteArray &name) {
        const QList<QByteArray> lines = refs.split('\n');
        for (const QByteArray &line : lines) {
            if (line.startsWith(QByteArray(name + ' '))) {
                return QString::fromLatin1(line.sliced(name.size() + 1));
            }
        }
        return QString();
    };
    const auto exists = [&gitDirectory](const char *name) {
        return gitDirectory.exists(QLatin1String(name));
    };
    using Kind = Operation::Kind;
    // A rebase comes first, because it can leave the others' files too.
    if (exists("rebase-apply/applying")) {
        operation.kind = Kind::ApplyPatches;
    } else if (exists("rebase-merge") || exists("rebase-apply")) {
        operation.kind = Kind::Rebase;
        const QDir state(gitDirectory.filePath(exists("rebase-merge") ? QStringLiteral("rebase-merge") : QStringLiteral("rebase-apply")));
        // A rebase that keeps merges can stop at one of them.
        const QByteArray merged = firstLine(gitDirectory.filePath(QStringLiteral("MERGE_HEAD")));
        operation.commit = merged.isEmpty() ? commitOf("REBASE_HEAD") : QString::fromLatin1(merged);
        operation.onto = QString::fromLatin1(firstLine(state.filePath(QStringLiteral("onto"))));
        if (const QByteArray branch = firstLine(state.filePath(QStringLiteral("head-name"))); branch.startsWith("refs/heads/")) {
            operation.rebasedBranch = shortName(branch);
        }
        const bool isMergeBackend = exists("rebase-merge");
        operation.step = firstLine(state.filePath(isMergeBackend ? QStringLiteral("msgnum") : QStringLiteral("next"))).toInt();
        operation.stepCount = firstLine(state.filePath(isMergeBackend ? QStringLiteral("end") : QStringLiteral("last"))).toInt();
        // Not if the commit is already in the branch, for the user to edit, or if Git will try it again.
        operation.canBeSkipped = !isMergeBackend || (exists("rebase-merge/stopped-sha") && !exists("rebase-merge/amend"));
    } else if (const QString picked = commitOf("CHERRY_PICK_HEAD"); !picked.isEmpty()) {
        operation.kind = Kind::CherryPick;
        operation.commit = picked;
        operation.canBeSkipped = true;
    } else if (const QString reverted = commitOf("REVERT_HEAD"); !reverted.isEmpty()) {
        operation.kind = Kind::Revert;
        operation.commit = reverted;
        operation.canBeSkipped = true;
    } else if (exists("MERGE_HEAD")) {
        operation.kind = Kind::Merge;
        operation.commit = QString::fromLatin1(firstLine(gitDirectory.filePath(QStringLiteral("MERGE_HEAD"))));
    } else if (const QByteArray next = firstLine(gitDirectory.filePath(QStringLiteral("sequencer/todo"))); !next.isEmpty()) {
        // Between two commits of a series, only this file is left.
        operation.kind = next.startsWith("revert") ? Kind::Revert : Kind::CherryPick;
    } else if (!operation.conflicts.isEmpty()) {
        operation.kind = Kind::Conflicts;
    }
    if (operation.isApplying() && exists("sequencer")) {
        // Git compares these too, to tell whether it can go back.
        const QByteArray expectedHead = firstLine(gitDirectory.filePath(QStringLiteral("sequencer/abort-safety")));
        operation.abortEffect =
            QString::fromLatin1(expectedHead) == commitOf("HEAD") ? Operation::AbortEffect::RemovesCommits : Operation::AbortEffect::KeepsEverything;
    }
}
}

Request Repository::loadOperation(Callback<Operation> done) const
{
    const auto request = GitRunner::newRequest();
    const auto run = [weak = std::weak_ptr(request), git = m_git](const GitArguments &arguments, const GitRunner::Finished &finished) {
        git.run(weak.lock(), arguments, finished);
    };
    const auto runOrFail = [run, done](const GitArguments &arguments, const std::function<void(const QByteArray &)> &then) {
        run(arguments, [done, then](const GitResult &result) {
            if (result.ok()) {
                then(result.output);
            } else {
                done(std::unexpected(result.error));
            }
        });
    };

    // Reads the names of the commits that are known by now, which is the last step.
    const auto describe = [runOrFail, done](Operation operation) {
        QList<QByteArray> ids{operation.commit.toLatin1(), operation.onto.toLatin1()};
        ids.removeAll(QByteArray());
        if (ids.isEmpty()) {
            done(operation);
            return;
        }
        GitArguments findNames{"for-each-ref", "--exclude=refs/remotes/*/HEAD", "--format=%(objectname) %(*objectname) %(refname)"};
        for (const QByteArray &id : ids) {
            findNames << "--points-at=" + id;
        }
        findNames << "refs/heads" << "refs/remotes" << "refs/tags";
        runOrFail(findNames, [=](const QByteArray &names) mutable {
            const QList<QByteArray> lines = names.split('\n');
            const auto nameOf = [&lines](const QString &commit) {
                for (const QByteArray &line : lines) {
                    if (!commit.isEmpty() && line.first(qMax(line.lastIndexOf(' '), 0)).split(' ').contains(commit.toLatin1())) {
                        return shortName(line.sliced(line.lastIndexOf(' ') + 1));
                    }
                }
                return QString();
            };
            if (operation.kind == Operation::Kind::Merge || operation.kind == Operation::Kind::Conflicts) {
                operation.commitName = nameOf(operation.commit);
            }
            operation.ontoName = nameOf(operation.onto);
            if (operation.commit.isEmpty()) {
                done(operation);
                return;
            }
            const GitArguments readSubject{"rev-list", "--no-walk", "--no-commit-header", "--encoding=UTF-8", "--format=%h %s", operation.commit.toLatin1()};
            runOrFail(readSubject, [=](const QByteArray &output) mutable {
                const QString line = QString::fromUtf8(output).trimmed();
                operation.shortCommit = line.section(QLatin1Char(' '), 0, 0);
                operation.subject = line.section(QLatin1Char(' '), 1);
                done(operation);
            });
        });
    };

    runOrFail({"ls-files", "-z", "--unmerged"}, [=, gitDirectory = QDir(m_gitDirectory)](const QByteArray &unmerged) {
        const Operation found{.conflicts = parseConflicts(unmerged)};
        runOrFail(readRefs, [=](const QByteArray &refs) {
            Operation operation = found;
            identify(operation, gitDirectory, refs);
            if (operation.kind != Operation::Kind::Conflicts) {
                describe(operation);
                return;
            }
            // Git doesn't record where these come from. If it was a stash, that has the same version of the file.
            const auto file = std::ranges::find_if(operation.conflicts, [](const Conflict &conflict) {
                return conflict.theirs.exists();
            });
            operation.commit = squashedCommit(gitDirectory);
            if (file == operation.conflicts.cend()) {
                describe(operation);
                return;
            }
            const GitArguments findStash{"log",
                                         "--walk-reflogs",
                                         "--no-show-signature",
                                         "--raw",
                                         "--no-abbrev",
                                         "--diff-merges=first-parent",
                                         "--find-object=" + file->theirs.id,
                                         "--encoding=UTF-8",
                                         "--format=%x00%gs",
                                         "refs/stash",
                                         "--"};
            run(findStash, [=, id = file->theirs.id](const GitResult &result) mutable {
                // This fails if there are no stashes.
                operation.stash = result.ok() ? stashWith(id, result.output) : QString();
                if (!operation.stash.isEmpty()) {
                    operation.commit.clear(); // Left over from an earlier squash merge.
                }
                describe(operation);
            });
        });
    });
    return Request(request);
}

void Repository::unlessOperationUnfinished(Callback<void> done, const std::function<void()> &then) const
{
    m_git.runChange(readRefs, [done, then, gitDirectory = QDir(m_gitDirectory)](const GitResult &result) {
        Operation operation;
        identify(operation, gitDirectory, result.output);
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (operation.kind != Operation::Kind::None) {
            done(std::unexpected(GitError{
                .command = {},
                .output = i18n("A merge, rebase, cherry-pick or revert is unfinished in this working tree. Finish or abort it first."),
            }));
        } else {
            then();
        }
    });
}

void Repository::unlessOperationChanged(const Operation &operation, Callback<void> done, const std::function<void()> &then) const
{
    m_git.runChange(readRefs, [operation, done, then, gitDirectory = QDir(m_gitDirectory)](const GitResult &result) {
        Operation now;
        identify(now, gitDirectory, result.output);
        const auto position = [](const Operation &operation) {
            return std::tie(operation.kind, operation.commit, operation.onto, operation.rebasedBranch, operation.step);
        };
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (position(now) != position(operation)) {
            done(std::unexpected(GitError{.command = {}, .output = i18n("What is unfinished has changed since the confirmation was shown, so nothing was done.")}));
        } else {
            then();
        }
    });
}

Request Repository::loadResolvedFiles(Callback<QList<QByteArray>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"ls-files", "-z", "--resolve-undo"}, [done](const GitResult &result) {
        if (result.ok()) {
            QList<QByteArray> paths;
            for (const Conflict &conflict : parseConflicts(result.output)) {
                paths << conflict.path;
            }
            done(paths);
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}

namespace
{
QByteArray commandOf(const Operation &operation)
{
    switch (operation.kind) {
    case Operation::Kind::CherryPick:
        return "cherry-pick";
    case Operation::Kind::Revert:
        return "revert";
    case Operation::Kind::Rebase:
        return "rebase";
    default:
        return "merge";
    }
}
}

void Repository::continueOperation(const Operation &operation, Callback<ApplyResult> done) const
{
    Q_ASSERT(operation.kind == Operation::Kind::Merge || operation.isApplying());
    // Git would open its editor for the message. GitRunner makes that accept the one it prepared.
    if (operation.isApplying()) {
        ApplyStep(m_git, commandOf(operation), done).goOn("--continue");
        return;
    }
    change({commandOf(operation), "--continue"}, [done](const std::expected<void, GitError> &result) {
        done(result.transform([] { return ApplyResult{}; }));
    });
}

void Repository::skipCommit(const Operation &operation, Callback<ApplyResult> done) const
{
    Q_ASSERT(operation.isApplying() && operation.canBeSkipped);
    const auto failed = [done](const std::expected<void, GitError> &result) {
        done(std::unexpected(result.error()));
    };
    unlessOperationChanged(operation, failed, [operation, done, git = m_git] {
        ApplyStep(git, commandOf(operation), done).goOn("--skip");
    });
}

void Repository::abortOperation(const Operation &operation, Callback<void> done) const
{
    Q_ASSERT(operation.canBeFinished());
    unlessOperationChanged(operation, done, [operation, done, repository = *this] {
        repository.change({commandOf(operation), "--abort"}, done);
    });
}
