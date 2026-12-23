#pragma once

#include "git/gitrunner.h"
#include "git/request.h"
#include "repository/applycommit.h"
#include "repository/blame.h"
#include "repository/checkout.h"
#include "repository/commit.h"
#include "repository/commitdetails.h"
#include "repository/confirmedfiles.h"
#include "repository/conflict.h"
#include "repository/diff.h"
#include "repository/filehistory.h"
#include "repository/filestamp.h"
#include "repository/historyfilter.h"
#include "repository/merge.h"
#include "repository/operation.h"
#include "repository/partialpatch.h"
#include "repository/pull.h"
#include "repository/push.h"
#include "repository/rebase.h"
#include "repository/ref.h"
#include "repository/remote.h"
#include "repository/reset.h"
#include "repository/startingmessage.h"
#include "repository/status.h"
#include "repository/storedfile.h"
#include "repository/tree.h"
#include "repository/worktree.h"
#include "repository/worktreeremoval.h"

#include <QList>
#include <QString>

#include <expected>
#include <functional>
#include <memory>
#include <optional>

class Transfer;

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

/// How a correction is melted into the commit it is for.
enum class CorrectionKind {
    /// The commit keeps its message.
    Fixup,
    /// The messages are combined.
    Squash,
};

/// What Repository::findCommit() found.
struct CommitMatch {
    /// The commit's full id, or empty if there is no match.
    QString id = {};
    /// There is no single match because several objects' ids start with the text.
    bool isAmbiguous = false;
};

/**
 * The one interface the UI uses to read and change a Git repository.
 *
 * Every read is asynchronous: it returns a Request at once and calls back later. See Request for how
 * superseded reads are discarded. A read may safely outlive the Repository.
 *
 * Changes return nothing, because once started they always run to the end. Start them only through
 * ActionRunner, which allows one at a time. Those that use the network take a Transfer, which can cancel
 * them.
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
    /// Whether there are files to check out, unlike in a bare repository.
    bool hasWorkTree() const;

    Request loadHead(Callback<Head> done) const;
    Request loadRefs(Callback<Refs> done) const;

    /**
     * Streams the commits reachable from branches, tags, @p head and what other worktrees have checked out, that @p filter
     * lets through, children before parents. A commit keeps its real parents, even those the filter leaves out.
     * @p commits is called with each batch, then @p done once.
     */
    Request loadHistory(const Head &head, const HistoryFilter &filter, std::function<void(const QList<Commit> &)> commits, Callback<void> done) const;

    /**
     * Finds the commits that changed one file, under all the names it has had. If @p file is in the history of
     * @p head, that includes later changes, and otherwise only those up to @p file.
     */
    Request loadFileHistory(const FileRevision &file, const Head &head, Callback<FileHistory> done) const;

    /// Finds the commit that each line of a file comes from. This is slow for a long file with a long history.
    Request loadBlame(const BlamedFile &file, const BlameOptions &options, Callback<Blame> done) const;
    /// Finds where a line, given by its number in the origin, was in the file before that. The origin must have a previous file.
    Request loadPreviousLine(const Blame::Origin &origin, int line, Callback<int> done) const;

    /// Finds the commit that a SHA, the start of one, or the name of a branch or tag stands for.
    Request findCommit(const QString &text, Callback<CommitMatch> done) const;

    /// Reads the parts of a commit that the history leaves out.
    Request loadCommitDetails(const QString &id, Callback<CommitDetails> done) const;
    /// Finds the branches and tags a commit can be reached from. Slow in large repositories.
    Request loadContainingRefs(const QString &id, Callback<ContainingRefs> done) const;
    /// Finds the closest tag among a commit and its ancestors. Slow in large repositories.
    Request loadNearestTag(const QString &id, Callback<NearestTag> done) const;
    /**
     * Finds the commits that no branch, tag or HEAD would reach without @p ref, newest first. Only their
     * ids and subjects are filled in.
     */
    Request loadCommitsOnlyOn(const Ref &ref, const Head &head, Callback<QList<Commit>> done) const;

    /// Finds the commits that @p from reaches and @p to doesn't, newest first, with the same parts filled in.
    Request loadCommitsBetween(const QString &from, const QString &to, Callback<QList<Commit>> done) const;

    /// Finds the commits that @p commits reach and no branch or tag does, newest first, with the same parts filled in.
    /// There must be at least one.
    Request loadCommitsOnNoRef(const QStringList &commits, Callback<QList<Commit>> done) const;

    /// Reads a commit's parents in their order, with the same parts filled in.
    Request loadParents(const Commit &commit, Callback<QList<Commit>> done) const;

    /// Creates a branch at a commit without checking it out.
    void createBranch(const QString &name, const QString &commit, Callback<void> done) const;
    void renameBranch(const Ref &branch, const QString &name, Callback<void> done) const;
    /// Creates a lightweight tag, or an annotated one if there is a message.
    void createTag(const QString &name, const QString &commit, const QString &message, Callback<void> done) const;
    /// Deletes a branch or tag, merged or not. Fails if it no longer points where @p ref says.
    void deleteRef(const Ref &ref, Callback<void> done) const;

    /**
     * Checks something out and keeps uncommitted changes. Like the two below, it never overwrites an untracked or
     * ignored file, and fails without changing anything if it would lose work or another operation is unfinished.
     * If a new branch can't be checked out, it isn't created either.
     *
     * Don't call these directly: checkOut() in windows/checkout.h asks the user which one to use.
     */
    void checkOut(const CheckoutTarget &target, Callback<void> done) const;
    /// Stashes the changes to tracked files first. If the checkout then fails, they are put back.
    void stashAndCheckOut(const CheckoutTarget &target, const QString &message, Callback<void> done) const;
    /// Discards the changes to tracked files. Fails if these aren't exactly as in @p discarded by now.
    void discardAndCheckOut(const CheckoutTarget &target, const ConfirmedFiles &discarded, Callback<void> done) const;
    /// Lists the working trees, the main one first. A bare repository without any has only itself.
    Request loadWorktrees(Callback<QList<Worktree>> done) const;
    /// Finds the working tree, other than this one, that has a branch checked out.
    Request loadWorktreeOf(const Ref &branch, Callback<std::optional<Worktree>> done) const;
    /// Creates a worktree in a folder that doesn't exist or is empty, without changing this one. If that fails, the error says what
    /// was created nevertheless: Git can leave a new branch behind, and the worktree itself if only a hook failed.
    void createWorktree(const QByteArray &path, const CheckoutTarget &target, Callback<Worktree> done) const;
    /// Finds out what removing a worktree would delete. Its folder must exist. Slow if there are very many files.
    Request loadWorktreeRemoval(const Worktree &worktree, Callback<WorktreeRemoval> done) const;
    /**
     * Deletes a worktree with everything in its folder. @p lost are the commits from loadCommitsOnNoRef() for detachedCommits().
     * Fails without changing anything if what would be lost isn't exactly the same any more, if another worktree is inside it,
     * or if it is locked.
     */
    void removeWorktree(const WorktreeRemoval &removal, const QList<Commit> &lost, Callback<void> done) const;
    /// Removes the entries of worktrees that canBeCleanedUp(), and no others. Never deletes a folder: it fails if one is back by now.
    /// Fails without changing anything if one of them or the lost commits aren't the same any more.
    void removeMissingWorktrees(const QList<Worktree> &missing, const QList<Commit> &lost, Callback<void> done) const;

    /// Lists the files that a stash holds changes to, including its untracked files.
    Request loadStashFiles(const Ref &stash, Callback<QList<QByteArray>> done) const;
    /**
     * Stashes the changes to tracked files, and the untracked files if asked. Does nothing if there are none.
     * Without a message, Git describes the stash by its commit. Fails while another operation is unfinished.
     */
    void stash(const QString &message, bool includeUntracked, Callback<void> done) const;
    /**
     * Puts a stash's changes back into the working tree and keeps the stash. Like the two below, it finds the stash by
     * its commit, whatever its number is by now, and fails if it is gone. If the changes conflict, it fails and leaves
     * the conflicts in the working tree. Otherwise a failure changes nothing.
     */
    void applyStash(const Ref &stash, Callback<void> done) const;
    /// Applies a stash, then drops it if there were no conflicts. With @p onlyIfLatest, fails if there is a newer one.
    void popStash(const Ref &stash, bool onlyIfLatest, Callback<void> done) const;
    void dropStash(const Ref &stash, Callback<void> done) const;

    /// Finds the untracked and ignored files that a hard reset to @p commit replaces with files of its own.
    Request loadUntrackedInTheWay(const QString &commit, Callback<QList<ChangedFile>> done) const;
    /**
     * Moves the current branch to @p commit, or only HEAD if it is detached. Fails without changing anything if HEAD
     * isn't as in @p head, or if another operation is unfinished. A hard reset also fails if what it would
     * discard, the files of discardedByReset() and loadUntrackedInTheWay(), isn't exactly as in @p discarded by now.
     */
    void reset(ResetMode mode, const QString &commit, const Head &head, const ConfirmedFiles &discarded, Callback<void> done) const;

    /// Reads the configured remotes.
    Request loadRemotes(Callback<Remotes> done) const;
    /// Gets new commits, branches and tags. This never touches local branches or files.
    void fetch(const FetchOptions &options, const std::shared_ptr<Transfer> &transfer, Callback<void> done) const;
    /**
     * The first half of a pull: fetches a branch and finds out how the current one relates to it. Merge or rebase
     * separately, because that must not be cancelled. Fails if @p head isn't the current branch any more afterwards.
     */
    void fetchForPull(const PullSource &source, const Head &head, const std::shared_ptr<Transfer> &transfer, Callback<FetchedBranch> done) const;
    /**
     * Pushes one branch, and tags if asked, but nothing else that the user's configuration might add. A rejection is part of
     * the report, not a failure. A cancelled push may have reached the remote.
     */
    void push(const PushOptions &options, const std::shared_ptr<Transfer> &transfer, Callback<PushReport> done) const;
    /// Deletes @p branch on @p remote, unless it isn't where it was when last fetched, which is a rejection.
    void deleteRemoteBranch(const Ref &branch, const QString &remote, const std::shared_ptr<Transfer> &transfer, Callback<PushReport> done) const;
    void addRemote(const RemoteSettings &settings, Callback<void> done) const;
    /// Changes what differs between @p remote and @p settings, and leaves the rest as it is.
    void changeRemote(const Remote &remote, const RemoteSettings &settings, Callback<void> done) const;
    /// Removes a remote with its remote branches and the settings of local branches that follow them.
    void removeRemote(const Remote &remote, Callback<void> done) const;

    /// Finds out from the repository's actual state whether an operation is unfinished, whoever started it. Fails in a
    /// repository without a working tree.
    Request loadOperation(Callback<Operation> done) const;
    /// Lists the files whose conflicts were resolved since the unfinished operation began.
    Request loadResolvedFiles(Callback<QList<QByteArray>> done) const;
    /// Finishes an operation that canBeFinished(), with the message Git prepared. Fails while there are conflicts.
    /// Commits of a cherry-pick or revert that would change nothing are left out. For a rebase, use continueRebase().
    void continueOperation(const Operation &operation, Callback<ApplyResult> done) const;
    /// Goes on with a cherry-pick or revert without the commit it stopped at, if Operation::canBeSkipped. That discards what
    /// is staged and in conflict. Fails without changing anything if the operation isn't as in @p operation.
    void skipCommit(const Operation &operation, Callback<ApplyResult> done) const;
    /// Aborts an operation that canBeFinished(), see Operation::abortEffect. Fails if it has gone on or been replaced by now.
    void abortOperation(const Operation &operation, Callback<void> done) const;

    /**
     * Settles conflicts by taking one side's version of each file, in the index and on disk. That deletes a file the
     * side doesn't have. Each has to allow it, see Conflict::canUse(). Whatever else the file on disk contained is lost. Fails if the conflicts aren't the same any more.
     */
    void useSide(const QList<Conflict> &conflicts, ConflictSide side, Callback<void> done) const;
    /// Reads which merge tool is configured. Empty if none is.
    Request loadMergeTool(Callback<QString> done) const;
    /// Opens a file in the configured merge tool and waits until it closes. Git settles the conflict if that succeeded.
    void runMergeTool(const Conflict &conflict, Callback<MergeToolResult> done) const;
    /// Finds out which of these files, all in conflict, still contain conflict markers.
    Request loadConflictMarkers(const QList<QByteArray> &paths, Callback<QList<QByteArray>> done) const;

    /// Merges @p source, a ref's full name or a commit's id, into the current branch. Fails without changing anything if HEAD
    /// isn't as in @p head. Conflicts are an outcome, not a failure.
    void merge(const QByteArray &source, MergeMode mode, const Head &head, Callback<MergeOutcome> done) const;

    /**
     * Cherry-picks or reverts one commit on the current branch or detached HEAD. For a merge commit, @p mainline is the
     * number of the parent that its changes are relative to, counted from 1. For others it is 0. Fails without changing
     * anything if HEAD isn't as in @p head. Conflicts are an outcome, not a failure. If the result has no changes, no
     * commit is created and nothing is left unfinished.
     */
    void applyCommit(ApplyMode mode, const QString &commit, int mainline, const Head &head, Callback<ApplyResult> done) const;

    /// Works out what rebasing the current branch onto a commit would do. Leaves RebasePlan::uncommitted empty.
    Request loadRebasePlan(const Head &head, const QString &onto, Callback<RebasePlan> done) const;
    /// Rebases the current branch as the plan says. Fails without changing anything if HEAD isn't as in @p head, if there are
    /// uncommitted changes, or if another operation is unfinished. Conflicts are an outcome, not a failure.
    void rebase(const Head &head, const QString &onto, Callback<RebaseOutcome> done) const;

    /// Goes on with a rebase, whoever started it. Fails while there are conflicts.
    void continueRebase(Callback<RebaseOutcome> done) const;
    /// Goes on with a rebase without the commit it stopped at, if Operation::canBeSkipped. That discards all uncommitted changes
    /// to tracked files. Fails without changing anything if the rebase isn't as in @p operation.
    void skipRebasedCommit(const Operation &operation, Callback<RebaseOutcome> done) const;

    /// Lists the uncommitted changes. Fails in a repository without a working tree.
    Request loadStatus(Callback<WorkingTreeStatus> done) const;

    /// Puts the files from WorkingTreeStatus::unstaged into the index as they are on disk. For a file in conflict, that settles it.
    void stage(const QList<ChangedFile> &files, Callback<void> done) const;
    /// Makes the files from WorkingTreeStatus::staged in the index the same as in HEAD. The files on disk stay as they are.
    void unstage(const QList<ChangedFile> &files, Callback<void> done) const;
    /// Stages, unstages or discards some lines of a diff. Fails without changing anything if the file is no longer as in that diff.
    void changeLines(LineAction action, const LineSelection &selection, Callback<void> done) const;
    /// Whether discard() takes the file. Not so for submodules, other repositories and files in conflict.
    static bool canDiscard(const ChangedFile &file);
    /// Notes the state of files on disk, to notice whether they have changed since.
    FileStamps stampFiles(const QList<ChangedFile> &files) const;
    /**
     * Makes files from WorkingTreeStatus::unstaged on disk the same as in the index, and deletes those that aren't in it.
     * Fails without changing anything if one has changed since @p stamps were taken.
     */
    void discard(const QList<ChangedFile> &files, const FileStamps &stamps, Callback<void> done) const;
    /// Adds untracked files to the .gitignore in the root folder.
    void ignore(const QList<ChangedFile> &files, Callback<void> done) const;

    /// Reads the message Git prepared for the next commit, such as for a merge, or else the user's template.
    Request loadStartingMessage(Callback<StartingMessage> done) const;
    /// Reads the messages of the latest commits that @p commit reaches, except merges, without repetitions.
    Request loadRecentMessages(const QString &commit, Callback<QStringList> done) const;
    /// Finds out whether the next commit will conclude a merge.
    Request loadIsMerging(Callback<bool> done) const;
    /// Commits what is staged, with the user's hooks and signing settings. The message must not be empty. Like the two below, it
    /// fails without changing anything if HEAD isn't as in @p head.
    void commit(const QString &message, const Head &head, Callback<void> done) const;
    /// Replaces the last commit by one with this message and what is staged.
    void amend(const QString &message, const Head &head, Callback<void> done) const;
    /// Commits what is staged as a correction, which a rebase with autosquash later melts into @p target.
    void commitCorrection(CorrectionKind kind, const QString &target, const Head &head, Callback<void> done) const;
    /// Lists the remote branches that contain a commit, such as "origin/main".
    Request loadRemoteBranchesWith(const QString &commit, Callback<QStringList> done) const;

    /// Lists the files that differ, in Git's order.
    Request loadChanges(const Comparison &comparison, Callback<QList<ChangedFile>> done) const;
    /**
     * Reads the patch of one file from loadChanges(). A patch of more than @p sizeLimit bytes, or with a line that
     * would be slow to display, is only counted: see FileDiff::isTooLarge. A limit of 0 means none.
     */
    Request loadFileDiff(const Comparison &comparison, const ChangedFile &file, const DiffOptions &options, qsizetype sizeLimit, Callback<FileDiff> done) const;

    /// Lists every file of a commit, in Git's order, in which the files of a folder are always next to each other.
    Request loadTree(const QString &commit, Callback<QList<TreeFile>> done) const;
    /// Finds one file of a commit, or nothing if the commit doesn't have it.
    Request loadTreeFile(const FileRevision &file, Callback<std::optional<TreeFile>> done) const;
    /// Reads the contents of a file from its blob id, or nothing if they have more than @p sizeLimit bytes.
    Request loadBlob(const QByteArray &id, qsizetype sizeLimit, Callback<std::optional<QByteArray>> done) const;
    /// Reads a file on disk, or nothing if it is gone, isn't a regular file or has more than @p sizeLimit bytes.
    std::optional<QByteArray> readWorkingFile(const QByteArray &path, qsizetype sizeLimit) const;

    /**
     * Shows how a file from loadChanges() differs in the user's difftool. This only reads, but nothing stops the tool, not even
     * the end of the app. @p done is called when the tool closes, or if it doesn't work.
     */
    void openDifftool(const Comparison &comparison, const ChangedFile &file, Callback<void> done) const;
    /// The absolute path of a file in the working tree, or empty if there is no such file.
    QString workingFile(const QByteArray &path) const;
    /// Writes a stored version of a file to a path outside the repository, as a checkout would write it.
    Request saveVersion(const StoredFile &file, const QString &destination, Callback<void> done) const;

private:
    Repository(const QString &root, const QString &gitDirectory, bool hasWorkTree);
    /// Runs a change that consists of one command.
    void change(const GitArguments &arguments, Callback<void> done) const;
    /// Runs a change that consists of one command with this standard input.
    void changeWithInput(const GitArguments &arguments, const QByteArray &input, Callback<void> done) const;
    void discardUnchecked(const QList<ChangedFile> &files, Callback<void> done) const;
    /// Calls @p then, or @p done with an explanation if HEAD isn't as in @p head, which the user has seen.
    void unlessHeadChanged(const Head &head, Callback<void> done, const std::function<void()> &then) const;
    /// Calls @p then, or @p done with an explanation while a merge, rebase, cherry-pick or revert is unfinished.
    void unlessOperationUnfinished(Callback<void> done, const std::function<void()> &then) const;
    /// Calls @p then, or @p done with an explanation if the unfinished operation isn't at the same point as in @p operation.
    void unlessOperationChanged(const Operation &operation, Callback<void> done, const std::function<void()> &then) const;
    /// Calls @p then, or @p done with an explanation if one of the worktrees or the commits that would be lost with them have changed.
    void unlessWorktreesChanged(const QList<Worktree> &worktrees, const QList<Commit> &lost, Callback<void> done, const std::function<void()> &then) const;
    /// Runs a change that reads the files' paths from standard input, so that there can be any number of them.
    void changePaths(const GitArguments &arguments, const QList<ChangedFile> &files, Callback<void> done) const;
    /// Commits with a message given on standard input.
    void commitWith(const GitArguments &options, const QString &message, Callback<void> done) const;
    /// Runs a read as part of a change. Unlike other reads, nothing can stop it, so @p done is always called.
    template<typename T>
    static void readWithinChange(const std::function<Request(const Callback<T> &)> &read, const Callback<T> &done)
    {
        const auto request = std::make_shared<Request>();
        *request = read([request, done](const std::expected<T, GitError> &result) { done(result); });
    }
    /// For a check that comes before a change with a result. It only calls back if it fails.
    template<typename T>
    static Callback<void> failureOnly(const Callback<T> &done)
    {
        return [done](const std::expected<void, GitError> &result) {
            if (!result) {
                done(std::unexpected(result.error()));
            }
        };
    }
    /// Runs a change that consists of several commands, up to the first that fails.
    void changeInSteps(const QList<GitArguments> &commands, Callback<void> done) const;

    QString m_root;
    /// Where the state of this working tree is. For a linked worktree, that isn't the ".git" folder all share.
    QString m_gitDirectory;
    bool m_hasWorkTree;
    GitRunner m_git;
};
