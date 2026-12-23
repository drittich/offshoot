#pragma once

#include "repository/ref.h"
#include "windows/refdialogs.h"

#include <QDialog>

#include <optional>

class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QRadioButton;

/// Asks what happens to uncommitted changes during a checkout.
class LocalChangesDialog : public QDialog
{
    Q_OBJECT

public:
    enum class Choice {
        Keep,
        Stash,
        Discard,
    };

    /// @p target is what will be checked out, and @p fileCount how many files have changes.
    LocalChangesDialog(const QString &target, qsizetype fileCount, QWidget *parent);

    Choice choice() const;

private:
    QRadioButton *m_keep;
    QRadioButton *m_stash;
    QRadioButton *m_discard;
};

/// Lets the user find and pick a branch. The current one is shown, but can't be picked.
class CheckoutDialog : public QDialog
{
    Q_OBJECT

public:
    CheckoutDialog(const QList<Ref> &refs, QWidget *parent);

    /// A local or remote branch. There is one if the dialog was accepted.
    std::optional<Ref> branch() const;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void search(const QString &text);

    QLineEdit *m_search;
    QListWidget *m_list;
    QPushButton *m_accept;
};

/// Asks which local branch to use for a remote branch: a new one, or the existing one of that name.
class RemoteBranchDialog : public RefNameDialog
{
    Q_OBJECT

public:
    /// @p localName is the usual name for the local branch.
    RemoteBranchDialog(const Ref &remoteBranch, const QString &localName, const QList<Ref> &refs, QWidget *parent);

    /// The existing local branch to check out. If empty, create one called name().
    std::optional<Ref> existingBranch() const;

private:
    std::optional<Ref> m_existing;
    QRadioButton *m_useExisting = nullptr;
};
