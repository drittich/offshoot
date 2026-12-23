#pragma once

#include "repository/push.h"
#include "repository/ref.h"
#include "repository/remote.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class RemoteBranchFields;

/// Asks which branch to push where, and which tags to push with it.
class PushDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p branch is the current branch, or empty if HEAD is detached. @p introduction comes before what the dialog says about the choice.
    PushDialog(const Remotes &remotes, const Refs &refs, const QString &branch, const QString &introduction, QWidget *parent);

    /// Everything but the permission to overwrite.
    PushOptions options() const;
    /// The remote branch as it was last fetched, if the user wants to replace it.
    std::optional<Ref> overwritten() const;
    /// The local branch.
    Ref branch() const;

private:
    void suggest();
    void check();
    QString explanation() const;
    /// The remote branch chosen, if it was fetched.
    const Ref *knownTarget() const;
    /// Whether the local branch already follows the remote branch chosen.
    bool isUpstream() const;

    Remotes m_remotes;
    Refs m_refs;
    QString m_current;
    QString m_introduction;
    QComboBox *m_branch;
    RemoteBranchFields *m_target;
    QLabel *m_notice;
    QCheckBox *m_setUpstream;
    QCheckBox *m_overwrite;
    QListWidget *m_tags;
    QPushButton *m_accept;
};
