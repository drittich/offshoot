#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QWidget>

#include <memory>

/// Lists the repository's branches, remotes, tags and stashes.
class RefsTree : public QWidget
{
    Q_OBJECT

public:
    explicit RefsTree(QWidget *parent = nullptr);

    /// Empties the tree and stops any loading.
    void clear();

    /// Reads the refs. The ones already shown stay until the new ones arrive.
    void load(const std::shared_ptr<Repository> &repository);

Q_SIGNALS:
    void loaded(const Refs &refs);
    void loadFailed(const GitError &error);

private:
    Request m_loading;
};
