#include "views/refstree.h"

RefsTree::RefsTree(QWidget *parent)
    : QWidget(parent)
{
}

void RefsTree::clear()
{
    m_loading.cancel();
}

void RefsTree::load(const std::shared_ptr<Repository> &repository)
{
    m_loading = repository->loadRefs([this](const std::expected<Refs, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        Q_EMIT loaded(*result);
    });
}
