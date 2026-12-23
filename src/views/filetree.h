#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QSet>
#include <QWidget>

#include <memory>
#include <optional>

class FileMatches;
class FileTreeModel;
class FileViewer;
class QLabel;
class QLineEdit;
class QSplitter;
class QStackedWidget;
class QTreeView;

/// All files of a commit in their folders, beside the contents of the selected one.
class FileTree : public QWidget
{
    Q_OBJECT

public:
    explicit FileTree(QWidget *parent = nullptr);

    /**
     * Shows a commit's files. While the tree is hidden, it reads nothing. A commit never changes, so asking for the
     * same one again keeps what is shown. With another one, the same folders stay open and the same path selected.
     */
    void showCommit(const std::shared_ptr<Repository> &repository, const QString &commit);
    /// Shows a text in place of the files, but remembers the open folders and the selected path.
    void showMessage(const QString &text);
    /// Forgets everything, for another repository.
    void clear();

    /// The selected file, whether in the tree or among the matches of a search.
    std::optional<TreeFile> selectedFile() const;

    /// Selects a file and opens the folders it is in, once the commit is loaded. If the commit doesn't have the file, says so.
    void revealFile(const QByteArray &path);

    /// Lets the user type part of a file's name or path. The files that match take the place of the tree.
    void startSearch();

    FileViewer *viewer() const;
    /// The border between the files and the contents, whose position the owner may want to remember.
    QSplitter *splitter() const;

Q_SIGNALS:
    void loadFailed(const GitError &error);
    /// Another file, or none, is selected.
    void selectedFileChanged();
    /// The user asked for the menu of the selected file or folder.
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void showEvent(QShowEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void load();
    void setFiles(const QList<TreeFile> &files);
    /// Shows the tree, the matches or a message, whichever applies now.
    void updatePage();
    void search();
    /// Goes back to the tree and what was selected in it.
    void leaveSearch();
    /// Selects the row with the wanted path. If there is none, the tree says so, and the matches select the first one.
    void selectWanted();
    /// The rows shown, or null if there is a message in their place.
    QTreeView *currentView() const;
    void updateSelection();
    /// Shows the contents of the file now selected, in place of the previous one.
    void showSelectedFile();
    void readFailed(const GitError &error);

    QLineEdit *m_search;
    QStackedWidget *m_pages;
    QTreeView *m_tree;
    QTreeView *m_matchesView;
    QLabel *m_message;
    FileTreeModel *m_model;
    FileMatches *m_matches;
    FileViewer *m_viewer;
    QSplitter *m_splitter;

    std::shared_ptr<Repository> m_repository;
    QString m_commit;
    /// The files still have to be read, because the tree is hidden or reading something failed.
    bool m_needsLoading = false;
    bool m_isLoaded = false;
    /// What showMessage() was given.
    QString m_messageText;
    /// Set while the rows change, when the views' own signals mean nothing.
    bool m_isUpdating = false;
    Request m_loadingFiles;
    Request m_loadingContents;

    /// The path of the row that the user selected last, as in FileTreeModel::pathAt(). It may not be in this commit.
    QByteArray m_wanted;
    /// The same from before the search, to return to.
    QByteArray m_beforeSearch;
    bool m_wasSearching = false;
    QSet<QByteArray> m_openFolders;
    std::optional<TreeFile> m_selected;
    /// What the selected file contains, kept until the user has decided whether to show it if it is large.
    QByteArray m_contents;
};
