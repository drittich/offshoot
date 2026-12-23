#pragma once

#include "graph/graphlayout.h"
#include "repository/commit.h"

#include <QAbstractTableModel>
#include <QList>
#include <QTimer>

/// The rows and columns of the revision grid.
class RevisionModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    enum Column {
        MessageColumn,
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
    };

    explicit RevisionModel(QObject *parent = nullptr);

    void clear();
    /// Adds rows at the end. While many are arriving, they may appear a moment later.
    void append(const QList<Commit> &commits);
    /// Call when the history has been read, or has failed, so no more commits will come.
    void finish();

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    void insertWaiting();
    QString describeGraph(int row) const;

    QList<Commit> m_commits;
    GraphLayout m_graph;
    /// Commits that have no row yet.
    QList<Commit> m_waiting;
    QTimer m_insertTimer;
};
