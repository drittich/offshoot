#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFileInfo>

#include <utility>

Repository::Repository(const QString &root, const QString &gitDirectory, bool hasWorkTree)
    : m_root(root)
    , m_gitDirectory(gitDirectory)
    , m_hasWorkTree(hasWorkTree)
    , m_git(root)
{
}

QString Repository::root() const
{
    return m_root;
}

QString Repository::name() const
{
    return QFileInfo(m_root).fileName();
}

bool Repository::hasWorkTree() const
{
    return m_hasWorkTree;
}

void Repository::change(const GitArguments &arguments, Callback<void> done) const
{
    changeWithInput(arguments, {}, done);
}

void Repository::changeWithInput(const GitArguments &arguments, const QByteArray &input, Callback<void> done) const
{
    m_git.runChange(
        arguments,
        [done](const GitResult &result) {
            if (result.ok()) {
                done({});
            } else {
                done(std::unexpected(result.error));
            }
        },
        input);
}

void Repository::changeInSteps(const QList<GitArguments> &commands, Callback<void> done) const
{
    if (commands.isEmpty()) {
        done({});
        return;
    }
    change(commands.first(), [repository = *this, rest = commands.sliced(1), done](const std::expected<void, GitError> &result) {
        if (result) {
            repository.changeInSteps(rest, done);
        } else {
            done(result);
        }
    });
}

namespace
{
/// Git ends a single value with one newline. A path can contain others, so only that one goes.
QByteArray withoutFinalNewline(QByteArray output)
{
    if (output.endsWith('\n')) {
        output.chop(1);
    }
    return output;
}
}

Request Repository::open(const QString &path, Callback<std::shared_ptr<Repository>> done)
{
    const auto request = GitRunner::newRequest();
    const auto finish = [done](const QString &root, const QString &gitDirectory, bool hasWorkTree) {
        done(std::shared_ptr<Repository>(new Repository(QDir::cleanPath(root), gitDirectory, hasWorkTree)));
    };
    const GitRunner git(path);
    git.run(request, {"rev-parse", "--is-inside-work-tree", "--absolute-git-dir"}, [weak = std::weak_ptr(request), git, done, finish](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        // The path comes last because it may itself contain newlines.
        const QByteArray output = withoutFinalNewline(result.output);
        const qsizetype separator = output.indexOf('\n');
        const bool insideWorkTree = output.first(separator) == "true";
        const QString gitDirectory = QFile::decodeName(output.sliced(separator + 1));

        // Inside the .git folder itself, the repository meant is the one around it.
        const QFileInfo gitDirectoryInfo(gitDirectory);
        const bool insideDotGit = !insideWorkTree && gitDirectoryInfo.fileName() == QLatin1String(".git");
        // Another Git directory can name its folder in its configuration, as a submodule's does. If not, it is bare.
        const GitRunner workTreeGit = insideDotGit ? GitRunner(gitDirectoryInfo.path()) : git;
        workTreeGit.run(weak.lock(), {"rev-parse", "--show-toplevel"}, [done, finish, insideWorkTree, gitDirectory](const GitResult &result) {
            const QString root = result.ok() ? QFile::decodeName(withoutFinalNewline(result.output)) : QString();
            if (result.ok() && (insideWorkTree || QFileInfo(root).isDir())) {
                finish(root, gitDirectory, true);
            } else if (!insideWorkTree) {
                finish(gitDirectory, gitDirectory, false);
            } else {
                done(std::unexpected(result.error));
            }
        });
    });
    return Request(request);
}

Request Repository::loadHead(Callback<Head> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"symbolic-ref", "--quiet", "HEAD"}, [weak = std::weak_ptr(request), git = m_git, done](const GitResult &result) {
        // With --quiet, exit code 1 means only that HEAD is detached.
        if (!result.ok() && result.exitCode != 1) {
            done(std::unexpected(result.error));
            return;
        }
        Head head;
        head.branch = QString::fromUtf8(withoutFinalNewline(result.output));
        if (head.branch.startsWith(QLatin1String("refs/heads/"))) {
            head.branch.remove(0, qstrlen("refs/heads/"));
        }

        git.run(weak.lock(), {"rev-parse", "--verify", "--quiet", "HEAD"}, [weak, git, done, head](const GitResult &result) mutable {
            // Likewise, exit code 1 means the branch has no commits yet.
            if (!result.ok() && (result.exitCode != 1 || head.isDetached())) {
                done(std::unexpected(result.error));
                return;
            }
            head.commit = QString::fromLatin1(withoutFinalNewline(result.output));
            if (!head.isDetached()) {
                done(head);
                return;
            }
            git.run(weak.lock(), {"rev-parse", "--short", head.commit.toLatin1()}, [done, head](const GitResult &result) mutable {
                if (!result.ok()) {
                    done(std::unexpected(result.error));
                    return;
                }
                head.shortCommit = QString::fromLatin1(withoutFinalNewline(result.output));
                done(head);
            });
        });
    });
    return Request(request);
}

void Repository::unlessHeadChanged(const Head &head, Callback<void> done, const std::function<void()> &then) const
{
    readWithinChange<Head>(
        [this](const Callback<Head> &finished) {
            return loadHead(finished);
        },
        [head, done, then](const std::expected<Head, GitError> &now) {
            if (!now) {
                done(std::unexpected(now.error()));
            } else if (now->commit != head.commit || now->branch != head.branch) {
                done(std::unexpected(GitError{
                    .command = {},
                    .output = i18n("HEAD has changed since it was last read here, so nothing was done. Another program may have committed or "
                                   "checked something out. The window shows the present state now, so check it and try again."),
                }));
            } else {
                then();
            }
        });
}
