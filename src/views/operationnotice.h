#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <KMessageWidget>

#include <memory>

/**
 * Says that a merge, rebase or similar is unfinished, for as long as it is.
 *
 * Its buttons are the actions added to it. The feature that owns them adds and removes them as
 * operation() changes.
 */
class OperationNotice : public KMessageWidget
{
    Q_OBJECT

public:
    explicit OperationNotice(QWidget *parent = nullptr);

    /// Hides the notice and stops any loading.
    void clear();
    /// Reads whether an operation is unfinished. The notice stays as it is until that is known.
    void load(const std::shared_ptr<Repository> &repository, const Head &head);

    /// The operation read last. Its kind is None if there is none.
    const Operation &operation() const;

Q_SIGNALS:
    /// The state was read again, whether or not it changed. Comes after operationChanged().
    void loaded();
    void operationChanged();
    void loadFailed(const GitError &error);

private:
    void show(const Operation &operation, const Head &head);

    Operation m_operation;
    Request m_loading;
};
