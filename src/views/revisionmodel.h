#pragma once

#include "repository/commit.h"

#include <QAbstractTableModel>
#include <QList>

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
        ColumnCount,
    };

    using QAbstractTableModel::QAbstractTableModel;

    void clear();
    void append(const QList<Commit> &commits);

    const Commit &commitAt(int row) const;
    /// The row of a commit, or -1. Searching from @p firstRow skips the rows known not to be it.
    int rowOf(const QString &id, int firstRow = 0) const;
    /// The loaded commits that have this one as a parent.
    QList<Commit> childrenOf(const QString &id) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Commit> m_commits;
};
