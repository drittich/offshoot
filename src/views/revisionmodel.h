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
        AuthorColumn,
        DateColumn,
        ShaColumn,
        ColumnCount,
    };

    using QAbstractTableModel::QAbstractTableModel;

    void clear();
    void append(const QList<Commit> &commits);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Commit> m_commits;
};
