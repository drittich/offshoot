#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QPersistentModelIndex>
#include <QWidget>

#include <memory>
#include <optional>

class QLabel;
class QStackedLayout;
class QTreeView;
class RevisionModel;

/// Lists commits, or explains why there are none.
class RevisionGrid : public QWidget
{
    Q_OBJECT

public:
    explicit RevisionGrid(QWidget *parent = nullptr);

    /// Empties the grid and stops any loading.
    void clear();

    /// Loads the history. The rows already shown stay until the first new ones arrive.
    void load(const std::shared_ptr<Repository> &repository, const Head &head);

    /// The selected commit; of several, the one selected last.
    std::optional<Commit> selectedCommit() const;
    /// The loaded commits that have this one as a parent.
    QList<Commit> childrenOf(const QString &id) const;

    /// Where on the screen to open a menu about the selected commit.
    QPoint selectedPosition() const;

    /// Shows these refs as labels on their commits.
    void setRefs(const Refs &refs);

    /// Selects a commit by its full id and scrolls to it. If the history is still loading, that
    /// happens once the commit arrives, unless something else is selected first.
    void selectCommit(const QString &id);

Q_SIGNALS:
    void loadFailed(const GitError &error);
    /// selectedCommit() is another commit, or the same one after a refresh.
    void selectedCommitChanged();
    /// The user asked for the menu of the selected commits.
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void updateSelectedCommit();
    /// Selects the wanted commit if it is in row @p from or below.
    void selectWanted(int from);

    RevisionModel *m_model;
    QTreeView *m_view;
    QLabel *m_emptyMessage;
    QStackedLayout *m_layout;
    /// The rows shown are from before the current load.
    bool m_rowsAreOld = false;
    bool m_isLoading = false;
    /// The commit to select when it arrives, or empty.
    QString m_wanted;
    Request m_history;
    QPersistentModelIndex m_selected;
};
