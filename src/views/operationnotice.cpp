#include "views/operationnotice.h"

#include <KLocalizedString>

namespace
{
/// The commit's abbreviation when no branch or tag has it. This is Git's usual length.
constexpr int shortIdLength = 7;

/// What is unfinished.
QString describe(const Operation &operation, const Head &head)
{
    switch (operation.kind) {
    case Operation::Kind::None:
        break;
    case Operation::Kind::Merge: {
        const QString source = operation.commitName.isEmpty() ? operation.commit.first(qMin(shortIdLength, operation.commit.size())) : operation.commitName;
        return head.isDetached() ? i18n("The merge of “%1” is unfinished.", source) : i18n("The merge of “%1” into “%2” is unfinished.", source, head.branch);
    }
    case Operation::Kind::Rebase:
        return i18n("A rebase is unfinished.");
    case Operation::Kind::CherryPick:
        return operation.commit.isEmpty() ? i18n("A cherry-pick of several commits is unfinished.")
                                          : i18n("The cherry-pick of “%1” is unfinished.", operation.subject);
    case Operation::Kind::Revert:
        return operation.commit.isEmpty() ? i18n("A revert of several commits is unfinished.")
                                          : i18n("The revert of “%1” is unfinished.", operation.subject);
    case Operation::Kind::ApplyPatches:
        return i18n("Applying patches is unfinished.");
    case Operation::Kind::Conflicts:
        return i18n("There are unresolved conflicts.");
    }
    return {};
}

/// What the user can do about it.
QString advise(const Operation &operation)
{
    QStringList parts;
    if (!operation.conflicts.isEmpty()) {
        parts << i18np("%1 file is in conflict.", "%1 files are in conflict.", operation.conflicts.size());
    }
    if (operation.canBeSkipped()) {
        parts << (operation.conflicts.isEmpty()
                      ? i18n("Continue to commit the result, skip this commit, or abort the whole operation.")
                      : i18n("Once you have resolved the conflicts, you can continue. Or skip this commit, or abort the whole operation."));
    } else if (operation.isApplying()) {
        parts << i18n("Continue with the remaining commits, or abort to leave them out.");
    } else if (operation.canBeFinished()) {
        parts << (operation.conflicts.isEmpty() ? i18n("Continue to commit the result, or abort to go back to the state before.")
                                                : i18n("Once you have resolved the conflicts, you can continue. Or abort to go back to the state before."));
    } else if (operation.kind != Operation::Kind::Conflicts) {
        parts << i18n("Continue or abort it on the command line.");
    }
    return parts.join(QLatin1Char(' '));
}
}

OperationNotice::OperationNotice(QWidget *parent)
    : KMessageWidget(parent)
{
    setObjectName(QStringLiteral("operationNotice"));
    setMessageType(KMessageWidget::Warning);
    setTextFormat(Qt::PlainText);
    setWordWrap(true);
    setCloseButtonVisible(false);
    hide();
}

void OperationNotice::clear()
{
    m_loading.cancel();
    show({}, {});
}

void OperationNotice::load(const std::shared_ptr<Repository> &repository, const Head &head)
{
    m_loading = repository->loadOperation([this, head](const std::expected<Operation, GitError> &result) {
        if (result) {
            show(*result, head);
            Q_EMIT loaded();
        } else {
            Q_EMIT loadFailed(result.error());
        }
    });
}

const Operation &OperationNotice::operation() const
{
    return m_operation;
}

void OperationNotice::show(const Operation &operation, const Head &head)
{
    const bool changed = m_operation != operation;
    m_operation = operation;
    const bool isUnfinished = operation.kind != Operation::Kind::None;
    if (isUnfinished) {
        setText(describe(operation, head) + QLatin1Char(' ') + advise(operation));
    }
    if (changed) {
        Q_EMIT operationChanged();
    }
    setVisible(isUnfinished);
}
