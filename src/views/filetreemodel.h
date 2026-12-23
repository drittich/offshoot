#pragma once

#include "repository/tree.h"

#include <QAbstractItemModel>
#include <QList>

#include <memory>
#include <optional>

/**
 * A commit's files in their folders, for a QTreeView with one column.
 *
 * It works out a folder's rows only when they are first needed, so it can take a very large tree at once.
 */
class FileTreeModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    explicit FileTreeModel(QObject *parent = nullptr);
    ~FileTreeModel() override;

    /// Shows these files, which are in the order of Repository::loadTree().
    void setFiles(const QList<TreeFile> &files);
    const QList<TreeFile> &files() const;

    /// The file in a row, or nothing for a folder.
    std::optional<TreeFile> fileAt(const QModelIndex &index) const;
    /// The path of a row. That of a folder ends in a slash, so it always differs from a file's.
    QByteArray pathAt(const QModelIndex &index) const;
    /// The row with such a path, or an invalid index.
    QModelIndex find(const QByteArray &path) const;

    /// How to show one file, named @p name, in any view.
    static QVariant fileData(const TreeFile &file, const QString &name, int role);

    QModelIndex index(int row, int column, const QModelIndex &parent = {}) const override;
    QModelIndex parent(const QModelIndex &child) const override;
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    bool hasChildren(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;

private:
    struct Node;
    Node *nodeAt(const QModelIndex &index) const;
    /// Works out the rows of a folder, if that wasn't done yet.
    void fill(Node *folder) const;

    QList<TreeFile> m_files;
    std::unique_ptr<Node> m_root;
};
