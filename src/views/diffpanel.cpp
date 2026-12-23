#include "views/diffpanel.h"

#include <QSplitter>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

DiffPanel::DiffPanel(QWidget *parent)
    : QWidget(parent)
    , m_files(new FileList)
    , m_splitter(new QSplitter(Qt::Horizontal))
{
    m_splitter->setChildrenCollapsible(false);
    m_splitter->addWidget(m_files);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->addWidget(m_splitter);
    setFocusProxy(m_files);
}

void DiffPanel::showComparisons(const std::shared_ptr<Repository> &repository, const QList<Group> &groups)
{
    if (repository == m_repository && !m_needsLoading && std::ranges::equal(groups, m_groups, {}, &Group::comparison, &Group::comparison)) {
        return;
    }
    clear();
    m_repository = repository;
    m_groups = groups;
    m_needsLoading = true;
    if (isVisible()) {
        load();
    }
}

void DiffPanel::clear()
{
    m_loadingFiles.cancel();
    m_repository.reset();
    m_groups.clear();
    m_needsLoading = false;
    m_files->clear();
}

FileList *DiffPanel::fileList() const
{
    return m_files;
}

QSplitter *DiffPanel::splitter() const
{
    return m_splitter;
}

void DiffPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_needsLoading) {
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
    m_loadingFiles = m_repository->loadChanges(group.comparison, [this, title = group.title](const std::expected<QList<ChangedFile>, GitError> &result) {
        if (!result) {
            m_needsLoading = true;
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_loaded.append({title, *result});
        loadNextGroup();
    });
}
