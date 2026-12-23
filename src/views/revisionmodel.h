#pragma once

#include "repository/commit.h"
#include "repository/ref.h"

#include <QAbstractTableModel>
#include <QHash>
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

    enum Role {
        /// The commit's refs as a QList<Ref>, in the order to show them.
        RefsRole = Qt::UserRole + 100,
    };

    using QAbstractTableModel::QAbstractTableModel;

    void clear();
    void append(const QList<Commit> &commits);
    void setRefs(const QList<Ref> &refs);

    /// The row of a commit, searching from row @p from, or -1.
    int rowOf(const QString &commit, int from = 0) const;

    const Commit &commitAt(int row) const;
    /// The loaded commits that have this one as a parent.
    QList<Commit> childrenOf(const QString &id) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Commit> m_commits;
    QHash<QString, QList<Ref>> m_refs;
};
