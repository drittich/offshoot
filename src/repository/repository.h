#pragma once

#include "git/gitrunner.h"
#include "git/request.h"
#include "repository/commit.h"
#include "repository/commitdetails.h"
#include "repository/diff.h"
#include "repository/historyfilter.h"
#include "repository/ref.h"

#include <QList>
#include <QString>

#include <expected>
#include <functional>
#include <memory>

/// What HEAD points at.
struct Head {
    /// The current branch without "refs/heads/", or empty when HEAD is detached.
    QString branch;
    /// The checked-out commit, or empty when the branch has no commits yet.
    QString commit;
    /// Abbreviated commit, set only when HEAD is detached.
    QString shortCommit;

    bool isDetached() const
    {
        return branch.isEmpty();
    }
};

/**
 * The one interface the UI uses to read from a Git repository.
 *
 * Every read is asynchronous: it returns a Request at once and calls back later. See Request for how
 * superseded reads are discarded. A read may safely outlive the Repository.
 */
class Repository
{
public:
    template<typename T>
    using Callback = std::function<void(std::expected<T, GitError>)>;

    /// Opens the repository containing @p path, which may be any folder in it.
    static Request open(const QString &path, Callback<std::shared_ptr<Repository>> done);

    /// The working tree's root, or the Git directory of a bare repository.
    QString root() const;
    /// The name of the root folder.
    QString name() const;

    Request loadHead(Callback<Head> done) const;
    Request loadRefs(Callback<Refs> done) const;

    /**
     * Streams the commits reachable from branches, tags and @p head that @p filter lets through,
     * children before parents. A commit keeps its real parents, even those the filter leaves out.
     * @p commits is called with each batch, then @p done once.
     */
    Request loadHistory(const Head &head, const HistoryFilter &filter, std::function<void(const QList<Commit> &)> commits, Callback<void> done) const;

    /// Reads the parts of a commit that the history leaves out.
    Request loadCommitDetails(const QString &id, Callback<CommitDetails> done) const;
    /// Finds the branches and tags a commit can be reached from. Slow in large repositories.
    Request loadContainingRefs(const QString &id, Callback<ContainingRefs> done) const;
    /// Finds the closest tag among a commit and its ancestors. Slow in large repositories.
    Request loadNearestTag(const QString &id, Callback<NearestTag> done) const;

    /// Lists the files that differ, in Git's order.
    Request loadChanges(const Comparison &comparison, Callback<QList<ChangedFile>> done) const;
    /**
     * Reads the patch of one file from loadChanges(). A patch of more than @p sizeLimit bytes, or with a line that
     * would be slow to display, is only counted: see FileDiff::isTooLarge. A limit of 0 means none.
     */
    Request loadFileDiff(const Comparison &comparison, const ChangedFile &file, qsizetype sizeLimit, Callback<FileDiff> done) const;

private:
    explicit Repository(const QString &root);

    QString m_root;
    GitRunner m_git;
};
