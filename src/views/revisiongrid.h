#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QHash>
#include <QPersistentModelIndex>
#include <QStringList>
#include <QWidget>

#include <memory>
#include <optional>

class QLabel;
class QTreeView;
class QVBoxLayout;
class QuickSearch;
class RevisionModel;

/// Lists commits, or explains why there are none.
class RevisionGrid : public QWidget
{
    Q_OBJECT

public:
    explicit RevisionGrid(QWidget *parent = nullptr);

    /// Puts a bar above the commits, inside the grid, so that the grid's shortcuts work in it too.
    void addBar(QWidget *bar);

    /// Empties the grid, drops the filter and stops any loading.
    void clear();

    /// Loads the history. The rows already shown stay until the new ones include the selected commits and
    /// those in view, so that these don't move. New commits appear when the grid is scrolled to the top.
    void load(const std::shared_ptr<Repository> &repository, const Head &head);

    /// Shows these commits and nothing else, or @p message if there are none. Rows shown before stay where they are if
    /// they are still among them. The first time, @p selected is the commit to select.
    void showCommits(const QList<Commit> &commits, const QString &selected, const QString &message);

    /// What part of the history is shown.
    const HistoryFilter &filter() const;
    /// Shows another part of the history, reading it again. Before the first load this only sets what to
    /// load. The selected commit stays selected if it is still shown.
    void setFilter(const HistoryFilter &filter);

    /// The selected row; of several, the one selected last. In a repository with a working tree, the first rows
    /// are the working directory and the index.
    std::optional<Revision> selectedRevision() const;
    /// The same if it is a commit. Commands that need a real commit are available only if there is one.
    std::optional<Commit> selectedCommit() const;
    /// All selected rows, in the order they were selected.
    QList<Revision> selectedRevisions() const;
    /// The loaded commits that have this one as a parent.
    QList<Commit> childrenOf(const QString &id) const;
    /// The parents of the selected row. Uncommitted work leads from the working directory to the index, and from there to HEAD.
    QList<Revision> selectedParents() const;
    /// The child of the selected row that is closest to it in the grid.
    std::optional<Revision> nearestChild() const;
    /// Whether a row is shown, or might be if the history finished loading or the filter changed.
    bool mayShow(const Revision &revision) const;

    /// The search by typing in the grid.
    QuickSearch *quickSearch() const;

    /// Where on the screen to open a menu about the selected commit.
    QPoint selectedPosition() const;

    /// A loaded commit by its full id.
    std::optional<Commit> findCommit(const QString &id) const;

    /// Shows these refs as labels on their commits.
    void setRefs(const Refs &refs);

    /// Marks this commit as the base for comparisons, or none for an empty id. Loading and clearing keep it.
    void setComparisonBase(const QString &id);

    /// Shows dates as how long ago they were, which is the default, or in full.
    void setRelativeDates(bool relative);

    /// Shows the numbers of uncommitted changes, or none while they aren't known.
    void setStatus(const std::optional<WorkingTreeStatus> &status);

    /// Selects the row of the index or the working directory if there is one, or a commit with selectCommit().
    void selectRevision(const Revision &revision);
    /// Selects a commit by its full id and scrolls to it. If the history is still loading, that
    /// happens once the commit arrives, unless something else is selected first. If the filter leaves
    /// it out, it becomes the missingCommit().
    void selectCommit(const QString &id);

    /// The commit that selectCommit() couldn't find because of the filter, or empty. It is selected if
    /// another filter shows it.
    const QString &missingCommit() const;

Q_SIGNALS:
    void loadFailed(const GitError &error);
    void filterChanged();
    void missingCommitChanged();
    /// selectCommit() couldn't find this commit, though there is no filter.
    void commitNotFound(const QString &id);
    /// selectedRevision() is another one, or the same one after a refresh.
    void selectedCommitChanged();
    /// selectedRevisions() are others, or selectedCommitChanged() was emitted.
    void selectionChanged();
    /// The user clicked a row, even one that was selected already.
    void rowClicked();
    /// The user asked for the menu of the selected commits.
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void changeEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    /// What the user is looking at, to find it again after a refresh.
    struct Place {
        /// The selected rows in the order they were selected.
        QList<Revision> selected;
        /// The one that selectedRevision() returns.
        std::optional<Revision> latest;
        /// The rows in view from the top down. Empty if the grid is scrolled to the top.
        QList<Revision> visible;
        /// That one was in view.
        bool selectionIsVisible = false;
    };

    void sizeColumns();
    Place currentPlace() const;
    /// The rows in view from the top down, or nothing if the grid is scrolled to the top.
    QList<Revision> scrolledRevisions() const;
    /// Whether the new rows that have arrived are enough to return to the current place.
    bool placeHasArrived() const;
    void restoreSelection(const Place &place);
    int rowOf(const Revision &revision) const;
    void restoreScrolling(const Place &place);
    bool isInView(const QModelIndex &index) const;

    void updateSelectionOrder();
    void updateSelectedCommit();
    void startLoading();
    /// Removes the commits, leaving only the rows for uncommitted work.
    void resetRows();
    void selectRow(int row);
    void showRows(const QList<Commit> &commits);
    void showRefs();
    /// Shows a text in place of the commits. An empty one removes it.
    void showMessage(const QString &name, const QString &text);
    void setMissingCommit(const QString &id);
    /// Selects the wanted commit if it is in row @p from or below.
    void selectWanted(int from);

    RevisionModel *m_model;
    QTreeView *m_view;
    QuickSearch *m_quickSearch;
    /// Covers the empty view, which stays visible beneath it and so keeps the focus.
    QLabel *m_emptyMessage;
    QVBoxLayout *m_layout;
    std::shared_ptr<Repository> m_repository;
    Head m_head;
    HistoryFilter m_filter;
    Refs m_refs;
    /// The rows shown are from before the current load.
    bool m_rowsAreOld = false;
    bool m_isLoading = false;
    bool m_isRestoring = false;
    /// The commit to select when it arrives, or empty.
    QString m_wanted;
    /// The wanted commit was asked for, so not finding it needs an explanation.
    bool m_wantedByUser = false;
    QString m_missing;
    /// Commits that arrived but aren't shown yet. After a refresh they wait for the place the user is at.
    /// Filtered ones are laid out together at the end: until then each missing parent would take up a lane.
    QList<Commit> m_found;
    /// The position in m_found of each commit, filled in only after a refresh.
    QHash<QString, qsizetype> m_foundRows;
    Request m_history;
    QPersistentModelIndex m_selected;
    /// The selected rows in the order they were selected. Rows only move when all of them are replaced.
    QList<int> m_selectionOrder;
    /// The order has changed since selectionChanged() was last emitted.
    bool m_selectionHasChanged = false;
};
