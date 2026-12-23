#pragma once

#include "graph/graphlayout.h"
#include "repository/commit.h"
#include "repository/ref.h"
#include "repository/status.h"

#include <QAbstractTableModel>
#include <QHash>
#include <QList>
#include <QTimer>

#include <optional>

/// The rows and columns of the revision grid.
class RevisionModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        MessageColumn,
        BodyColumn,
        AuthorColumn,
        DateColumn,
        ShaColumn,
        /// Shown first, but numbered last so that a row's first column has its subject.
        GraphColumn,
        ColumnCount,
    };

    enum Role {
        /// The GraphRow to draw, for any column.
        GraphRole = Qt::UserRole,
        /// The commit's refs as a QList<Ref>, in the order to show them.
        RefsRole = Qt::UserRole + 100,
        /// The Revision the row stands for, for any column.
        RevisionRole,
        /// Whether the row is the marked base for comparisons.
        ComparisonBaseRole,
    };

    explicit RevisionModel(QObject *parent = nullptr);

    void clear();
    /// Adds the rows for the working directory and the index to the empty model. The index leads to @p head, unless that is empty.
    void addUncommittedRows(const QString &head);
    /// How many rows come before the first commit.
    int uncommittedRowCount() const;
    /// The changes to count in those rows. Not known if empty. Survives clear().
    void setStatus(const std::optional<WorkingTreeStatus> &status);
    /// Adds rows at the end. While many are arriving, they may appear a moment later.
    void append(const QList<Commit> &commits);
    /// Call when the history has been read, or has failed, so no more commits will come.
    void finish();
    void setRefs(const QList<Ref> &refs);
    /// Marks a commit as the base for comparisons, or none for an empty id. Survives clear().
    void setComparisonBase(const QString &id);
    /// Highlights the commits with this author. An empty name highlights none.
    void setHighlightedAuthor(const QString &author);
    /// Whether dates are shown as how long ago they were.
    void setRelativeDates(bool relative);

    /// The row of a commit, searching from row @p from, or -1.
    int rowOf(const QString &commit, int from = 0) const;
    /// The rows of many commits, in the same order. This goes through all the rows only once.
    QList<int> rowsOf(const QStringList &commits) const;

    Revision revisionAt(int row) const;
    /// Only for a row that is a commit.
    const Commit &commitAt(int row) const;
    /// The loaded commits that have this one as a parent.
    QList<Commit> childrenOf(const QString &id) const;
    /// The closest row above that is a child of the one in @p row, or -1.
    int nearestChild(int row) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    void insertWaiting();
    void changed(Column first, Column last);
    QString describeGraph(int row) const;
    /// What the graph's description calls the commit in a row.
    QString nameInGraph(int row) const;

    /// One for each row. Those for uncommitted work have only a subject.
    QList<Commit> m_commits;
    int m_uncommittedRows = 0;
    std::optional<WorkingTreeStatus> m_status;
    GraphLayout m_graph;
    /// Commits that have no row yet.
    QList<Commit> m_waiting;
    QTimer m_insertTimer;
    QHash<QString, QList<Ref>> m_refs;
    QString m_comparisonBase;
    QString m_highlightedAuthor;
    bool m_relativeDates = true;
};
