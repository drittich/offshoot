#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

namespace
{
QByteArray firstLine(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readLine().trimmed() : QByteArray();
}

/// The distinct paths that "git ls-files -z" prints as "<mode> <object> <stage>TAB<path>", once for each stage.
QList<QByteArray> pathsWithStages(const QByteArray &output)
{
    QList<QByteArray> paths;
    const QList<QByteArray> entries = output.split('\0');
    for (const QByteArray &entry : entries) {
        const qsizetype tab = entry.indexOf('\t');
        if (tab >= 0 && (paths.isEmpty() || paths.last() != entry.sliced(tab + 1))) {
            paths.append(entry.sliced(tab + 1));
        }
    }
    return paths;
}

/// Sets the kind and commit. @p refs lists CHERRY_PICK_HEAD and REVERT_HEAD, which needn't be files, with their commits.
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
    } else if (const QString picked = commitOf("CHERRY_PICK_HEAD"); !picked.isEmpty()) {
        operation.kind = Kind::CherryPick;
        operation.commit = picked;
    } else if (const QString reverted = commitOf("REVERT_HEAD"); !reverted.isEmpty()) {
        operation.kind = Kind::Revert;
        operation.commit = reverted;
    } else if (exists("MERGE_HEAD")) {
        operation.kind = Kind::Merge;
        operation.commit = QString::fromLatin1(firstLine(gitDirectory.filePath(QStringLiteral("MERGE_HEAD"))));
    } else if (const QByteArray next = firstLine(gitDirectory.filePath(QStringLiteral("sequencer/todo"))); !next.isEmpty()) {
        // Between two commits of a series, only this file is left.
        operation.kind = next.startsWith("revert") ? Kind::Revert : Kind::CherryPick;
    } else if (!operation.conflicts.isEmpty()) {
        operation.kind = Kind::Conflicts;
    }
}

/// "topic" for "refs/heads/topic", "origin/topic" for "refs/remotes/origin/topic".
QString shortName(const QByteArray &fullName)
{
    return QString::fromUtf8(fullName.sliced(fullName.indexOf('/', qstrlen("refs/")) + 1));
}
}

Request Repository::loadOperation(Callback<Operation> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"ls-files", "-z", "--unmerged"}, [weak = std::weak_ptr(request), git = m_git, gitDirectory = m_gitDirectory, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        Operation operation{.conflicts = pathsWithStages(result.output)};
        const GitArguments readRefs{"for-each-ref", "--include-root-refs", "--format=%(refname) %(objectname)", "CHERRY_PICK_HEAD", "REVERT_HEAD"};
        git.run(weak.lock(), readRefs, [weak, git, gitDirectory, done, operation](const GitResult &result) mutable {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            identify(operation, QDir(gitDirectory), result.output);
            if (operation.kind != Operation::Kind::Merge) {
                done(operation);
                return;
            }
            const GitArguments findName{"for-each-ref",
                                        "--points-at=" + operation.commit.toLatin1(),
                                        "--count=1",
                                        "--exclude=refs/remotes/*/HEAD",
                                        "--format=%(refname)",
                                        "refs/heads",
                                        "refs/remotes",
                                        "refs/tags"};
            git.run(weak.lock(), findName, [done, operation](const GitResult &result) mutable {
                if (!result.ok()) {
                    done(std::unexpected(result.error));
                    return;
                }
                if (const QByteArray name = result.output.trimmed(); !name.isEmpty()) {
                    operation.commitName = shortName(name);
                }
                done(operation);
            });
        });
    });
    return Request(request);
}

Request Repository::loadResolvedFiles(Callback<QList<QByteArray>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"ls-files", "-z", "--resolve-undo"}, [done](const GitResult &result) {
        if (result.ok()) {
            done(pathsWithStages(result.output));
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}

void Repository::continueOperation(const Operation &operation, Callback<void> done) const
{
    Q_ASSERT(operation.canBeFinished());
    // Git would open its editor for the message. GitRunner makes that accept the one it prepared.
    change({"merge", "--continue"}, done);
}

void Repository::abortOperation(const Operation &operation, Callback<void> done) const
{
    Q_ASSERT(operation.canBeFinished());
    m_git.runChange({"rev-parse", "--verify", "MERGE_HEAD"}, [operation, done, repository = *this](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (const QString commit = QString::fromLatin1(result.output.trimmed()); commit != operation.commit) {
            GitError error = result.error;
            error.output = i18n("The merge has changed since the confirmation was shown: it was of %1 and is now of %2.", operation.commit, commit);
            done(std::unexpected(error));
        } else {
            repository.change({"merge", "--abort"}, done);
        }
    });
}
