#pragma once

#include "repository/ref.h"
#include "repository/remote.h"

#include <QWidget>

class QComboBox;
class QLabel;

/// The part of a dialog that asks for a remote and one of its branches. The user can also type the name of a branch that isn't known here.
class RemoteBranchFields : public QWidget
{
    Q_OBJECT

public:
    /// Suggests the upstream of @p localBranch, or else the branch of the same name if the remote has one. @p localBranch may be empty.
    RemoteBranchFields(const Remotes &remotes, const Refs &refs, const QString &localBranch, QWidget *parent = nullptr);

    /// For a push: suggests where @p localBranch goes, which may be a branch that the remote doesn't have yet.
    void suggestFor(const QString &localBranch);

    /// Chooses a remote and a branch, which it needn't know.
    void choose(const QString &remote, const QString &branch);

    QString remote() const;
    /// The branch's name on the remote.
    QString branch() const;
    /// Why the branch can't have this name, or empty if it can.
    QString branchProblem() const;
    /// Whether the dialog needs a branch at all.
    void setBranchNeeded(bool isNeeded);

Q_SIGNALS:
    void changed();

private:
    void listBranches();
    void check();

    Remotes m_remotes;
    Refs m_refs;
    QString m_localBranch;
    bool m_suggestsNewBranch = false;
    QComboBox *m_remote;
    QComboBox *m_branch;
    QLabel *m_problem;
};
