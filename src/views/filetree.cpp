#include "views/filetree.h"

#include "views/filetreemodel.h"
#include "views/fileviewer.h"
#include "views/pathtext.h"

#include <KLocalizedString>

#include <QLabel>
#include <QScopedValueRollback>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{
/// Files over this many bytes are only described.
constexpr qsizetype sizeLimit = 50 * 1024 * 1024;
}

FileTree::FileTree(QWidget *parent)
    : QWidget(parent)
    , m_pages(new QStackedWidget)
    , m_tree(new QTreeView)
    , m_message(new QLabel)
    , m_model(new FileTreeModel(this))
    , m_viewer(new FileViewer)
    , m_splitter(new QSplitter(Qt::Horizontal))
{
    m_tree->setObjectName(QStringLiteral("fileTree"));
    m_tree->setAccessibleName(i18n("Files in the commit"));
    m_tree->setModel(m_model);
    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->setFrameShape(QFrame::NoFrame);

    m_message->setObjectName(QStringLiteral("fileTreeMessage"));
    m_message->setTextFormat(Qt::PlainText);
    m_message->setWordWrap(true);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setFocusPolicy(Qt::StrongFocus);

    m_pages->addWidget(m_tree);
    m_pages->addWidget(m_message);

    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_pages);
    m_splitter->addWidget(m_viewer);
    m_splitter->setStretchFactor(1, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->addWidget(m_splitter);
    setFocusProxy(m_tree);

    connect(m_tree->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FileTree::updateSelection);
    connect(m_tree, &QTreeView::expanded, this, [this](const QModelIndex &folder) {
        m_openFolders.insert(m_model->pathAt(folder));
    });
    connect(m_tree, &QTreeView::collapsed, this, [this](const QModelIndex &folder) {
        m_openFolders.remove(m_model->pathAt(folder));
    });
    connect(m_viewer, &FileViewer::loadLargeRequested, this, [this] {
        m_viewer->showFile(m_selected->path, m_contents, true);
    });
}

void FileTree::showCommit(const std::shared_ptr<Repository> &repository, const QString &commit)
{
    if (repository != m_repository || commit != m_commit) {
        m_loadingFiles.cancel();
        showFiles({});
        m_repository = repository;
        m_commit = commit;
        m_isLoaded = false;
        m_needsLoading = true;
    }
    if (m_needsLoading && isVisible()) {
        load();
    }
}

void FileTree::showMessage(const QString &text)
{
    m_loadingFiles.cancel();
    m_repository.reset();
    m_commit.clear();
    m_needsLoading = false;
    m_isLoaded = false;
    showFiles({});
    m_message->setText(text);
    showPage(m_message);
}

void FileTree::clear()
{
    m_wanted.clear();
    m_openFolders.clear();
    showMessage({});
}

std::optional<TreeFile> FileTree::selectedFile() const
{
    return m_selected;
}

FileViewer *FileTree::viewer() const
{
    return m_viewer;
}

QSplitter *FileTree::splitter() const
{
    return m_splitter;
}

void FileTree::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_needsLoading) {
        load();
    }
}

void FileTree::load()
{
    m_needsLoading = false;
    m_loadingFiles = m_repository->loadTree(m_commit, [this](const std::expected<QList<TreeFile>, GitError> &result) {
        if (!result) {
            readFailed(result.error());
            return;
        }
        m_isLoaded = true;
        showFiles(*result);
    });
}

void FileTree::showFiles(const QList<TreeFile> &files)
{
    {
        const QScopedValueRollback updating(m_isUpdating, true);
        m_model->setFiles(files);
        // Parents before what is in them, so that each is there to be opened.
        QList<QByteArray> folders = m_openFolders.values();
        std::ranges::sort(folders);
        for (const QByteArray &folder : std::as_const(folders)) {
            m_tree->expand(m_model->find(folder));
        }
    }
    if (m_isLoaded && files.isEmpty()) {
        m_message->setText(i18n("This commit has no files."));
        showPage(m_message);
    } else {
        showPage(m_tree);
    }
    selectWanted();
}

void FileTree::selectWanted()
{
    const QModelIndex row = m_model->find(m_wanted);
    {
        const QScopedValueRollback updating(m_isUpdating, true);
        if (row.isValid()) {
            m_tree->setCurrentIndex(row);
            m_tree->scrollTo(row);
        } else {
            m_tree->clearSelection();
        }
    }
    updateSelection();
    if (m_isLoaded && !m_wanted.isEmpty() && !row.isValid()) {
        const QByteArray name = m_wanted.endsWith('/') ? m_wanted.chopped(1) : m_wanted;
        m_viewer->showNotice(i18n("The selected commit doesn’t have “%1”.", pathText(name)));
    }
}

void FileTree::updateSelection()
{
    if (m_isUpdating) {
        return;
    }
    const QModelIndex row = m_tree->selectionModel()->selectedIndexes().value(0);
    if (row.isValid()) {
        m_wanted = m_model->pathAt(row);
    }
    if (std::exchange(m_selected, m_model->fileAt(row)) != m_selected) {
        showSelectedFile();
        Q_EMIT selectedFileChanged();
    } else if (!m_selected) {
        m_viewer->clear(); // It may have said that a file is missing.
    }
}

void FileTree::showSelectedFile()
{
    m_loadingContents.cancel();
    m_contents.clear();
    m_viewer->clear();
    if (!m_selected) {
        return;
    }
    if (m_selected->kind == TreeFile::Kind::Submodule) {
        m_viewer->showNotice(i18n("This is a submodule at commit %1.", QString::fromLatin1(m_selected->id)));
        return;
    }
    m_loadingContents = m_repository->loadBlob(m_selected->id, sizeLimit, [this](const std::expected<std::optional<QByteArray>, GitError> &result) {
        if (!result) {
            readFailed(result.error());
        } else if (!*result) {
            m_viewer->showNotice(i18n("This file is too large to be shown."));
        } else if (m_selected->kind == TreeFile::Kind::SymbolicLink) {
            m_viewer->showNotice(i18n("This is a symbolic link to %1.", pathText(**result)));
        } else {
            m_contents = **result;
            m_viewer->showFile(m_selected->path, m_contents);
        }
    });
}

void FileTree::readFailed(const GitError &error)
{
    // Refreshing tries again.
    m_needsLoading = true;
    m_isLoaded = false;
    Q_EMIT loadFailed(error);
}

void FileTree::showPage(QWidget *page)
{
    m_pages->setCurrentWidget(page);
    setFocusProxy(page);
}
