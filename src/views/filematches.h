#pragma once

#include "repository/tree.h"

#include <QAbstractListModel>
#include <QList>

#include <optional>

/// The files whose path contains a text, for a view with one column.
class FileMatches : public QAbstractListModel
{
    Q_OBJECT

public:
    using QAbstractListModel::QAbstractListModel;

    /// Shows the matches among these files. Those with the text in their own name come before those with it only in a folder's.
    void search(const QList<TreeFile> &files, const QString &text);
    void clear();

    std::optional<TreeFile> fileAt(const QModelIndex &index) const;
    QModelIndex find(const QByteArray &path) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

private:
    QList<TreeFile> m_files;
};
