#include "repository/repository.h"

#include <QFile>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <system_error>

namespace
{
/// Qt's file functions take a QString, which can't hold every path.
std::filesystem::path filePath(const QByteArray &path)
{
    return std::filesystem::path(path.toStdString());
}

/// Reads "git worktree list --porcelain -z": lines of a label and perhaps a value, with an empty one after each worktree.
QList<Worktree> parseWorktrees(const QByteArray &output)
{
    QList<Worktree> worktrees;
    const QList<QByteArray> lines = output.split('\0');
    for (const QByteArray &line : lines) {
        const qsizetype space = line.indexOf(' ');
        const QByteArray label = line.first(space < 0 ? line.size() : space);
        const QByteArray value = space < 0 ? QByteArray() : line.sliced(space + 1);
        if (label == "worktree") {
            // The main one is always first.
            worktrees.append(Worktree{.path = value, .isMain = worktrees.isEmpty()});
        } else if (worktrees.isEmpty()) {
            continue;
        } else if (label == "HEAD") {
            // Only zeros if there are no commits yet.
            if (value.count('0') != value.size()) {
                worktrees.last().commit = QString::fromLatin1(value);
            }
        } else if (label == "branch") {
            worktrees.last().branch = value;
        } else if (label == "bare") {
            worktrees.last().isBare = true;
        } else if (label == "locked") {
            worktrees.last().isLocked = true;
            worktrees.last().lockReason = QString::fromUtf8(value);
        } else if (label == "prunable") {
            worktrees.last().isPrunable = true;
        }
    }
    return worktrees;
}

void markMissing(QList<Worktree> &worktrees)
{
    for (Worktree &worktree : worktrees) {
        // Git says nothing about the folder of a locked one.
        if (worktree.isPrunable || worktree.isLocked) {
            std::error_code error;
            worktree.isMissing = !std::filesystem::exists(filePath(worktree.path), error) && !error;
        }
    }
}

void markOpen(QList<Worktree> &worktrees, const QByteArray &root)
{
    if (worktrees.isEmpty()) {
        return;
    }
    auto open = std::ranges::find(worktrees, root, &Worktree::path);
    if (open == worktrees.end()) {
        open = std::ranges::find_if(worktrees, [&root](const Worktree &worktree) {
            std::error_code error;
            return std::filesystem::equivalent(filePath(worktree.path), filePath(root), error);
        });
    }
    if (open == worktrees.end()) {
        // Git doesn't know the main one's folder if the Git directory is somewhere else, as in a submodule.
        open = worktrees.begin();
        open->path = root;
    }
    open->isOpen = true;
}

/// Fills in the abbreviated commits from lines of a full id and a short one.
void setShortCommits(QList<Worktree> &worktrees, const QByteArray &output)
{
    QHash<QString, QString> shortIds;
    const QStringList lines = QString::fromLatin1(output).split(u'\n', Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        shortIds.insert(line.section(u' ', 0, 0), line.section(u' ', 1));
    }
    for (Worktree &worktree : worktrees) {
        if (worktree.branch.isEmpty()) {
            worktree.shortCommit = shortIds.value(worktree.commit);
        }
    }
}
}

QByteArray Worktree::name() const
{
    const QByteArray last = path.sliced(path.lastIndexOf('/') + 1);
    return last.isEmpty() ? path : last;
}

QList<Worktree> worktreesInside(const Worktree &worktree, const QList<Worktree> &all)
{
    const QByteArray folder = worktree.path + '/';
    QList<Worktree> inside;
    for (const Worktree &other : all) {
        if (!other.isMissing && other.path.startsWith(folder)) {
            inside << other;
        }
    }
    return inside;
}

QStringList detachedCommits(const QList<Worktree> &worktrees)
{
    QStringList commits;
    for (const Worktree &worktree : worktrees) {
        if (worktree.branch.isEmpty() && !worktree.commit.isEmpty()) {
            commits << worktree.commit;
        }
    }
    return commits;
}

Request Repository::loadWorktrees(Callback<QList<Worktree>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request,
              {"worktree", "list", "--porcelain", "-z"},
              [weak = std::weak_ptr(request), git = m_git, root = QFile::encodeName(m_root), done](const GitResult &result) {
                  if (!result.ok()) {
                      done(std::unexpected(result.error));
                      return;
                  }
                  QList<Worktree> worktrees = parseWorktrees(result.output);
                  markMissing(worktrees);
                  markOpen(worktrees, root);

                  GitArguments abbreviate{"log", "--no-walk=unsorted", "--format=%H %h", "--no-show-signature", "--no-color"};
                  const qsizetype optionCount = abbreviate.size();
                  for (const Worktree &worktree : std::as_const(worktrees)) {
                      if (worktree.branch.isEmpty() && !worktree.commit.isEmpty()) {
                          abbreviate << worktree.commit.toLatin1();
                      }
                  }
                  if (abbreviate.size() == optionCount) {
                      done(worktrees);
                      return;
                  }
                  git.run(weak.lock(), abbreviate << "--", [worktrees, done](const GitResult &result) mutable {
                      if (!result.ok()) {
                          done(std::unexpected(result.error));
                          return;
                      }
                      setShortCommits(worktrees, result.output);
                      done(worktrees);
                  });
              });
    return Request(request);
}

Request Repository::loadWorktreeOf(const Ref &branch, Callback<std::optional<Worktree>> done) const
{
    return loadWorktrees([branch, done](const std::expected<QList<Worktree>, GitError> &worktrees) {
        if (!worktrees) {
            done(std::unexpected(worktrees.error()));
            return;
        }
        const auto found = std::ranges::find_if(*worktrees, [&branch](const Worktree &worktree) {
            return worktree.branch == branch.fullName && !worktree.isOpen;
        });
        done(found == worktrees->end() ? std::optional<Worktree>() : *found);
    });
}
