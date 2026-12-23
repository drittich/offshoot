#include "views/filetree.h"

#include "views/filematches.h"
#include "views/filetreemodel.h"
#include "views/fileviewer.h"
#include "views/pathtext.h"
#include "views/textview.h"

#include <KLocalizedString>

#include <QApplication>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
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
    , m_search(new QLineEdit)
    , m_pages(new QStackedWidget)
    , m_tree(new QTreeView)
    , m_matchesView(new QTreeView)
    , m_message(new QLabel)
    , m_model(new FileTreeModel(this))
    , m_matches(new FileMatches(this))
    , m_viewer(new FileViewer)
    , m_splitter(new QSplitter(Qt::Horizontal))
{
    m_search->setObjectName(QStringLiteral("fileSearch"));
    m_search->setPlaceholderText(i18n("Find a file…"));
    m_search->setAccessibleName(i18n("Find a file"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);

    m_tree->setObjectName(QStringLiteral("fileTree"));
    m_tree->setAccessibleName(i18n("Files in the commit"));
    m_tree->setModel(m_model);
    m_matchesView->setObjectName(QStringLiteral("fileMatches"));
    m_matchesView->setAccessibleName(i18n("Files found"));
    m_matchesView->setModel(m_matches);
    m_matchesView->setRootIsDecorated(false);
    m_matchesView->installEventFilter(this);
    for (QTreeView *view : {m_tree, m_matchesView}) {
        view->setHeaderHidden(true);
        view->setUniformRowHeights(true);
        view->setTextElideMode(Qt::ElideMiddle);
        view->setFrameShape(QFrame::NoFrame);
        connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FileTree::updateSelection);
    }

    m_message->setObjectName(QStringLiteral("fileTreeMessage"));
    m_message->setTextFormat(Qt::PlainText);
    m_message->setWordWrap(true);
    m_message->setAlignment(Qt::AlignCenter);
    m_message->setFocusPolicy(Qt::StrongFocus);

    m_pages->addWidget(m_tree);
    m_pages->addWidget(m_matchesView);
    m_pages->addWidget(m_message);
    m_viewer->textView()->setAccessibleName(i18n("Contents of the file"));
    auto *files = new QWidget;
    auto *filesLayout = new QVBoxLayout(files);
    filesLayout->setContentsMargins({});
    filesLayout->setSpacing(0);
    filesLayout->addWidget(m_search);
    filesLayout->addWidget(m_pages, 1);

    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(files);
    m_splitter->addWidget(m_viewer);
    m_splitter->setStretchFactor(1, 1);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->addWidget(m_splitter);
    setFocusProxy(m_tree);

    connect(m_search, &QLineEdit::textChanged, this, &FileTree::search);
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
        m_repository = repository;
        m_commit = commit;
        m_messageText.clear();
        m_isLoaded = false;
        m_needsLoading = true;
        setFiles({});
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
    m_messageText = text;
    setFiles({});
}

void FileTree::clear()
{
    m_search->clear();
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
    if (m_isLoaded) {
        // The selected file couldn't be read. Start afresh, so that it is read again.
        m_isLoaded = false;
        setFiles({});
    }
    m_loadingFiles = m_repository->loadTree(m_commit, [this](const std::expected<QList<TreeFile>, GitError> &result) {
        if (!result) {
            readFailed(result.error());
            return;
        }
        m_isLoaded = true;
        setFiles(*result);
    });
}

void FileTree::setFiles(const QList<TreeFile> &files)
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
    updatePage();
    selectWanted();
}

void FileTree::updatePage()
{
    const QScopedValueRollback updating(m_isUpdating, true);
    const QString wanted = m_search->text().trimmed();
    if (wanted.isEmpty()) {
        m_matches->clear();
    } else {
        m_matches->search(m_model->files(), wanted);
    }

    QString message = m_messageText;
    if (m_isLoaded && m_model->files().isEmpty()) {
        message = i18n("This commit has no files.");
    } else if (m_isLoaded && !wanted.isEmpty() && m_matches->rowCount() == 0) {
        message = i18n("No files match the search.");
    }
    m_message->setText(message);
    QWidget *page = !message.isEmpty() ? m_message : wanted.isEmpty() ? static_cast<QWidget *>(m_tree) : m_matchesView;
    m_pages->setCurrentWidget(page);
    setFocusProxy(page);
}

QTreeView *FileTree::currentView() const
{
    return qobject_cast<QTreeView *>(m_pages->currentWidget());
}

void FileTree::revealFile(const QByteArray &path)
{
    m_search->clear();
    m_wanted = path;
    selectWanted();
}

void FileTree::contextMenuEvent(QContextMenuEvent *event)
{
    const QTreeView *view = currentView();
    const QModelIndex row = view ? view->selectionModel()->selectedIndexes().value(0) : QModelIndex();
    if (!row.isValid()) {
        return;
    }
    const QWidget *viewport = view->viewport();
    if (event->reason() == QContextMenuEvent::Keyboard) {
        Q_EMIT contextMenuRequested(viewport->mapToGlobal(view->visualRect(row).center()));
    } else if (view->indexAt(viewport->mapFromGlobal(event->globalPos())) == row) {
        Q_EMIT contextMenuRequested(event->globalPos());
    }
}

void FileTree::startSearch()
{
    m_search->setFocus(Qt::ShortcutFocusReason);
    m_search->selectAll();
}

void FileTree::search()
{
    const bool isSearching = !m_search->text().trimmed().isEmpty();
    if (isSearching && !m_wasSearching) {
        m_beforeSearch = m_wanted;
    } else if (!isSearching && m_wasSearching) {
        m_wanted = m_beforeSearch;
    }
    m_wasSearching = isSearching;
    updatePage();
    if (currentView() == m_matchesView) {
        // While the user types, the best match is the one to show.
        m_matchesView->setCurrentIndex(m_matches->index(0));
        updateSelection();
    } else {
        selectWanted();
    }
}

void FileTree::leaveSearch()
{
    m_search->clear();
    setFocus(Qt::ShortcutFocusReason);
}

bool FileTree::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress) {
        return QWidget::eventFilter(watched, event);
    }
    switch (static_cast<QKeyEvent *>(event)->key()) {
    case Qt::Key_Escape:
        leaveSearch();
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (m_selected) {
            m_beforeSearch = m_wanted;
            leaveSearch();
        }
        return true;
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        // The user can go through the matches without leaving the search field.
        if (watched == m_search && currentView()) {
            QApplication::sendEvent(currentView(), event);
            return true;
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void FileTree::selectWanted()
{
    QModelIndex row;
    if (currentView() == m_tree) {
        row = m_model->find(m_wanted);
    } else if (currentView() == m_matchesView) {
        row = m_matches->find(m_wanted);
        if (!row.isValid()) {
            row = m_matches->index(0);
        }
    }
    if (QTreeView *view = currentView()) {
        const QScopedValueRollback updating(m_isUpdating, true);
        if (row.isValid()) {
            view->setCurrentIndex(row);
            view->scrollTo(row);
        } else {
            view->clearSelection();
        }
    }
    updateSelection();
    if (currentView() == m_tree && m_isLoaded && !m_wanted.isEmpty() && !row.isValid()) {
        const QByteArray name = m_wanted.endsWith('/') ? m_wanted.chopped(1) : m_wanted;
        m_viewer->showNotice(i18n("The selected commit doesn’t have “%1”.", pathText(name)));
    }
}

void FileTree::updateSelection()
{
    if (m_isUpdating) {
        return;
    }
    const QTreeView *view = currentView();
    const QModelIndex row = view ? view->selectionModel()->selectedIndexes().value(0) : QModelIndex();
    const std::optional<TreeFile> selected = view == m_matchesView ? m_matches->fileAt(row) : m_model->fileAt(row);
    if (row.isValid()) {
        m_wanted = selected ? selected->path : m_model->pathAt(row);
    }
    if (std::exchange(m_selected, selected) != selected) {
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
    Q_EMIT loadFailed(error);
}
