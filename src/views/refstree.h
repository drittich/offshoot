#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QSet>
#include <QWidget>

#include <memory>
#include <optional>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/// The left panel: a searchable tree of the repository's branches, remotes, tags, stashes and worktrees.
class RefsTree : public QWidget
{
    Q_OBJECT

public:
    explicit RefsTree(QWidget *parent = nullptr);

    /// Empties the tree and stops any loading.
    void clear();

    /// Reads the refs and worktrees. The ones already shown stay until the new ones arrive.
    void load(const std::shared_ptr<Repository> &repository);

    /// The refs read last. Empty until the first have been read.
    const Refs &refs() const;
    /// The ref in the current row, unless the search hides it.
    std::optional<Ref> selectedRef() const;
    /// The worktree in the current row, unless the search hides it.
    std::optional<Worktree> selectedWorktree() const;
    /// The worktrees read last, including the main one.
    const QList<Worktree> &worktrees() const;

    /// Moves to the search field, with its text selected.
    void startSearch();

Q_SIGNALS:
    void loaded(const Refs &refs);
    void loadFailed(const GitError &error);
    /// The refs are shown nevertheless.
    void worktreesFailed(const GitError &error);
    /// The user chose a branch, tag or worktree. This is its commit.
    void commitChosen(const QString &commit);
    void stashChosen(const Ref &stash);
    /// selectedRef() or selectedWorktree() may have changed.
    void selectedRefChanged();
    /// The user double-clicked the selected ref.
    void refDoubleClicked();
    /// The user double-clicked the selected worktree.
    void worktreeDoubleClicked();
    /// The user asked for the menu of the selected ref or worktree, or of the heading of the worktrees.
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void choose(const QTreeWidgetItem *item);
    void loadRefs(const std::shared_ptr<Repository> &repository);
    void show();
    void search(const QString &text);
    void filter();
    /// The keys of the open folders and sections.
    QSet<QString> openKeys() const;
    void setOpenKeys(const QSet<QString> &keys);

    Refs m_refs;
    QList<Worktree> m_worktrees;
    QLineEdit *m_search;
    QTreeWidget *m_tree;
    /// What the search looks for; empty when the whole tree is shown.
    QString m_searchText;
    /// What was open before searching, to return to afterwards.
    QSet<QString> m_openBeforeSearch;
    Request m_loading;
};
