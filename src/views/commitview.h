#pragma once

#include "git/request.h"
#include "repository/commitdetails.h"
#include "repository/repository.h"

#include <QTextBrowser>

#include <memory>
#include <optional>

/**
 * Shows one commit's full details.
 *
 * What the history already knows appears at once. The rest follows as it is read, with the slow
 * searches through branches and tags last.
 */
class CommitView : public QTextBrowser
{
    Q_OBJECT

public:
    explicit CommitView(QWidget *parent = nullptr);

    /// Shows a commit in place of the previous one. @p children are the commits it is a parent of.
    void showCommit(const std::shared_ptr<Repository> &repository, const Commit &commit, const QList<Commit> &children);
    void clearCommit();

    static QString personText(const Person &person);
    static QString dateText(const QDateTime &date);

Q_SIGNALS:
    /// A parent or child link was followed.
    void commitActivated(const QString &id);
    void contextMenuRequested(const QPoint &globalPosition);
    void loadFailed(const GitError &error);

protected:
    void changeEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void loadRefs();
    void render();
    QString commitLinks(const QStringList &ids) const;

    std::shared_ptr<Repository> m_repository;
    std::optional<Commit> m_commit;
    QStringList m_children;
    std::optional<CommitDetails> m_details;
    std::optional<ContainingRefs> m_containingRefs;
    std::optional<NearestTag> m_nearestTag;

    Request m_loadingDetails;
    Request m_loadingContainingRefs;
    Request m_loadingNearestTag;
};
