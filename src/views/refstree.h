#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QSet>
#include <QWidget>

#include <memory>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/// The left panel: a searchable tree of the repository's branches, remotes, tags and stashes.
class RefsTree : public QWidget
{
    Q_OBJECT

public:
    explicit RefsTree(QWidget *parent = nullptr);

    /// Empties the tree and stops any loading.
    void clear();

    /// Reads the refs. The ones already shown stay until the new ones arrive.
    void load(const std::shared_ptr<Repository> &repository);

    /// Moves to the search field, with its text selected.
    void startSearch();

Q_SIGNALS:
    void loaded(const Refs &refs);
    void loadFailed(const GitError &error);
    /// The user chose a ref. This is its commit, or for a stash the commit it was made on.
    void commitChosen(const QString &commit);

private:
    void choose(const QTreeWidgetItem *item);
    void show(const Refs &refs);
    void search(const QString &text);
    void filter();
    /// The keys of the open folders and sections.
    QSet<QString> openKeys() const;
    void setOpenKeys(const QSet<QString> &keys);

    QLineEdit *m_search;
    QTreeWidget *m_tree;
    /// What the search looks for; empty when the whole tree is shown.
    QString m_searchText;
    /// What was open before searching, to return to afterwards.
    QSet<QString> m_openBeforeSearch;
    Request m_loading;
};
