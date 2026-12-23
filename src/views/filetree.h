#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QSet>
#include <QWidget>

#include <memory>
#include <optional>

class FileTreeModel;
class FileViewer;
class QLabel;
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

    std::optional<TreeFile> selectedFile() const;

    FileViewer *viewer() const;
    /// The border between the files and the contents, whose position the owner may want to remember.
    QSplitter *splitter() const;

Q_SIGNALS:
    void loadFailed(const GitError &error);
    /// Another file, or none, is selected.
    void selectedFileChanged();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void load();
    void showFiles(const QList<TreeFile> &files);
    /// Selects the row with the wanted path, or says that there is none.
    void selectWanted();
    void updateSelection();
    /// Shows the contents of the file now selected, in place of the previous one.
    void showSelectedFile();
    void readFailed(const GitError &error);
    void showPage(QWidget *page);

    QStackedWidget *m_pages;
    QTreeView *m_tree;
    QLabel *m_message;
    FileTreeModel *m_model;
    FileViewer *m_viewer;
    QSplitter *m_splitter;

    std::shared_ptr<Repository> m_repository;
    QString m_commit;
    /// The files still have to be read, because the tree is hidden or reading something failed.
    bool m_needsLoading = false;
    bool m_isLoaded = false;
    /// Set while the rows change, when the views' own signals mean nothing.
    bool m_isUpdating = false;
    Request m_loadingFiles;
    Request m_loadingContents;

    /// The path of the row that the user selected last, as in FileTreeModel::pathAt(). It may not be in this commit.
    QByteArray m_wanted;
    QSet<QByteArray> m_openFolders;
    std::optional<TreeFile> m_selected;
    /// What the selected file contains, kept until the user has decided whether to show it if it is large.
    QByteArray m_contents;
};
