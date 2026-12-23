#include "views/diffpanel.h"

#include "views/fileviewer.h"
#include "views/imageview.h"

#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{
/// Patches over this many bytes are shown only on request.
constexpr qsizetype automaticSizeLimit = 1024 * 1024;

/// Image files over this many bytes are only described.
constexpr qsizetype imageSizeLimit = 50 * 1024 * 1024;
}

DiffPanel::DiffPanel(QWidget *parent)
    : QWidget(parent)
    , m_files(new FileList)
    , m_viewer(new FileViewer)
    , m_splitter(new QSplitter(Qt::Horizontal))
    , m_layout(new QVBoxLayout(this))
{
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_files);
    m_splitter->addWidget(m_viewer);
    m_splitter->setStretchFactor(1, 1);
    m_layout->setContentsMargins({});
    m_layout->setSpacing(0);
    m_layout->addWidget(m_splitter, 1);
    setFocusProxy(m_files);

    connect(m_files, &FileList::selectedFileChanged, this, &DiffPanel::showSelectedFile);
    connect(m_viewer, &FileViewer::loadLargeRequested, this, [this] {
        m_sizeLimit = 0;
        readDiff();
    });
    connect(m_viewer, &FileViewer::diffOptionsChanged, this, &DiffPanel::readDiff);
}

void DiffPanel::showComparisons(const std::shared_ptr<Repository> &repository, const QList<Group> &groups)
{
    const bool isSame = repository == m_repository && std::ranges::equal(groups, m_groups, [](const Group &a, const Group &b) {
        return a.comparison == b.comparison && a.path == b.path;
    });
    const bool canChange = std::ranges::any_of(groups, &Comparison::canChange, &Group::comparison);
    if (isSame && !m_needsLoading && !canChange) {
        return;
    }
    if (!isSame || !canChange) {
        clear();
    }
    m_repository = repository;
    m_groups = groups;
    m_needsLoading = true;
    if (isVisible()) {
        load();
    }
}

void DiffPanel::showFile(const std::shared_ptr<Repository> &repository, const Comparison &comparison, const ChangedFile &file)
{
    m_files->hide();
    m_repository = repository;
    m_groups = {{.title = {}, .comparison = comparison}};
    m_files->setGroups({{.title = {}, .files = {file}}});
}

void DiffPanel::clear()
{
    m_loadingFiles.cancel();
    m_repository.reset();
    m_groups.clear();
    m_needsLoading = false;
    m_files->clear();
}

std::optional<DiffPanel::ShownDiff> DiffPanel::shownDiff() const
{
    return m_viewer->showsText() ? m_shownDiff : std::nullopt;
}

void DiffPanel::markOutdated()
{
    m_shownDiff.reset();
}

void DiffPanel::showMessage(const QString &text)
{
    clear();
    m_viewer->showNotice(text);
}

void DiffPanel::addBar(QWidget *bar)
{
    m_layout->insertWidget(m_layout->count() - 1, bar);
}

FileList *DiffPanel::fileList() const
{
    return m_files;
}

std::optional<Comparison> DiffPanel::selectedComparison() const
{
    return m_files->selectedFile().transform([this](const FileList::Entry &selected) {
        return m_groups[selected.group].comparison;
    });
}

FileViewer *DiffPanel::viewer() const
{
    return m_viewer;
}

QSplitter *DiffPanel::splitter() const
{
    return m_splitter;
}

void DiffPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    const bool hasGivenFile = m_files->isHidden() && std::ranges::all_of(m_groups, &QByteArray::isEmpty, &Group::path); // From showFile().
    if (m_needsLoading && !hasGivenFile) {
        load();
    }
}

void DiffPanel::load()
{
    m_needsLoading = false;
    m_loaded.clear();
    loadNextGroup();
}

void DiffPanel::loadNextGroup()
{
    if (m_loaded.size() == m_groups.size()) {
        m_files->setGroups(std::exchange(m_loaded, {}));
        return;
    }
    const Group &group = m_groups[m_loaded.size()];
    m_loadingFiles = m_repository->loadChanges(group.comparison, [this, title = group.title, path = group.path](const std::expected<QList<ChangedFile>, GitError> &result) {
        if (!result) {
            m_needsLoading = true;
            Q_EMIT loadFailed(result.error());
            return;
        }
        QList<ChangedFile> files = *result;
        if (!path.isEmpty()) {
            files.removeIf([&path](const ChangedFile &file) {
                return file.path != path;
            });
        }
        m_loaded.append({title, files});
        loadNextGroup();
    });
}

void DiffPanel::showSelectedFile()
{
    m_loadingDiff.cancel();
    const std::optional<FileList::Entry> selected = m_files->selectedFile();
    std::optional<std::pair<QByteArray, Comparison>> shown;
    if (selected) {
        shown.emplace(selected->file.path, m_groups[selected->group].comparison);
    }
    // When uncommitted work is read again, the reader keeps their place in the file.
    if (!shown || shown != m_shown) {
        m_shown = shown;
        m_sizeLimit = automaticSizeLimit;
        m_shownDiff.reset();
        m_viewer->clear();
    }
    readDiff();
}

void DiffPanel::readDiff()
{
    const std::optional<FileList::Entry> selected = m_files->selectedFile();
    if (!selected) {
        return;
    }
    const Comparison &comparison = m_groups[selected->group].comparison;
    const DiffOptions options = m_viewer->diffOptions();
    const auto show = [this, comparison, file = selected->file, options](const std::expected<FileDiff, GitError> &result) {
        if (!result) {
            readFailed(result.error());
            return;
        }
        m_shownDiff = {.comparison = comparison, .file = file, .options = options};
        if (result->isBinary && ImageView::canShow(file.path)) {
            readImages(comparison, file, *result);
        } else {
            m_viewer->showDiff(file, *result);
        }
    };
    m_loadingDiff = m_repository->loadFileDiff(comparison, selected->file, options, m_sizeLimit, show);
}

void DiffPanel::readImages(const Comparison &comparison, const ChangedFile &file, const FileDiff &diff)
{
    using Contents = std::optional<QByteArray>;
    const auto describe = [this, file, diff] {
        m_viewer->showDiff(file, diff);
    };
    // Calls back with nothing if the file doesn't exist on that side.
    const auto readSide = [this, describe, file](const Revision &side, int mode, const QByteArray &id, const std::function<void(const Contents &)> &done) {
        const bool isOnDisk = side.kind == Revision::Kind::WorkingDirectory;
        if (isOnDisk && (mode != 0 || file.status == ChangedFile::Status::Untracked)) {
            const QByteArray &path = file.isFromDisk && !file.oldPath.isEmpty() ? file.oldPath : file.path;
            if (const Contents contents = m_repository->readWorkingFile(path, imageSizeLimit)) {
                done(contents);
            } else {
                describe();
            }
            return;
        }
        if (mode == 0) {
            done({});
            return;
        }
        m_loadingDiff = m_repository->loadBlob(id, imageSizeLimit, [this, describe, done](const std::expected<Contents, GitError> &result) {
            if (!result) {
                readFailed(result.error());
            } else if (!*result) {
                describe();
            } else {
                done(*result);
            }
        });
    };
    readSide(comparison.from, file.oldMode, file.oldId, [=, this](const Contents &before) {
        readSide(comparison.to, file.newMode, file.newId, [=, this](const Contents &after) {
            m_viewer->showImageDiff(file, diff, before, after);
        });
    });
}

void DiffPanel::readFailed(const GitError &error)
{
    m_shownDiff.reset();
    m_viewer->clear();
    m_needsLoading = true;
    Q_EMIT loadFailed(error);
}
