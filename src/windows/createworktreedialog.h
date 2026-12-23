#pragma once

#include "repository/checkout.h"
#include "repository/ref.h"
#include "repository/worktree.h"

#include <QDialog>
#include <QList>

#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

/// What the user chose to create a worktree from.
struct WorktreeSource {
    /// How to show it: a branch or tag, or a commit's short id and subject.
    QString name;
    QString commit;
    QString shortId;
    /// Local branches that could be checked out instead of creating one.
    QList<Ref> branches = {};
    /// The user chose one of these, so suggest it.
    bool prefersExisting = false;
    /// The remote branch that a new branch can track, if this is one.
    std::optional<Ref> remoteBranch = {};
    /// The name to suggest for a new branch.
    QString newBranch = {};
};

/// Asks for the folder of a new worktree and what to check out there, and explains what isn't possible.
class CreateWorktreeDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p root is the open worktree's folder, or a bare repository's.
    CreateWorktreeDialog(const WorktreeSource &source, const QList<Ref> &refs, const QList<Worktree> &worktrees, const QString &root, QWidget *parent);

    QByteArray path() const;
    CheckoutTarget target() const;
    /// Whether to open the worktree once it exists.
    bool opensWorktree() const;

private:
    std::optional<Ref> existingBranch() const;
    QString newBranch() const;
    /// The other worktree, or this one, that has the branch checked out.
    std::optional<Worktree> userOf(const Ref &branch) const;
    bool isRegistered(const QString &path) const;
    QString suggestedFolder() const;
    QString branchProblem() const;
    QString folderProblem() const;
    /// Something worth knowing about the folder that doesn't prevent using it.
    QString folderHint() const;
    void browse();
    void explainBranch();
    /// Updates everything that depends on the choices.
    void check();

    WorktreeSource m_source;
    QList<Ref> m_refs;
    QList<Worktree> m_worktrees;
    QString m_root;
    /// Where the suggested folder is, and how its name starts.
    QString m_parentFolder;
    QString m_prefix;
    /// The user typed a folder, so don't suggest another.
    bool m_isFolderChosen = false;

    QRadioButton *m_useExisting;
    QComboBox *m_existing;
    QLabel *m_existingState;
    QRadioButton *m_createNew;
    QLineEdit *m_name;
    QCheckBox *m_track = nullptr;
    QRadioButton *m_detach;
    QLineEdit *m_folder;
    QCheckBox *m_open;
    QLabel *m_problem;
    QPushButton *m_accept;
};
