#pragma once

#include "repository/ref.h"
#include "repository/remote.h"

#include <QDialog>

#include <optional>

class QCheckBox;
class QPushButton;
class QRadioButton;
class RemoteBranchFields;

/// How to bring in what is new on a remote.
enum class PullAction {
    Merge,
    Rebase,
    /// Leave the current branch alone.
    FetchOnly,
};

/// Asks what to pull into the current branch, and how.
class PullDialog : public QDialog
{
    Q_OBJECT

public:
    struct Situation {
        /// The current branch, or empty if HEAD is detached.
        QString branch;
        /// Why nothing can be merged or rebased now, so that only a fetch is possible. Empty if it can.
        QString problem;
        /// The action to suggest.
        PullAction action;
        /// What to explain otherwise, such as why the user has to choose. May be empty.
        QString explanation = {};
        /// What to suggest pulling from, instead of the upstream.
        std::optional<PullSource> source = {};
    };

    PullDialog(const Remotes &remotes, const Refs &refs, const Situation &situation, QWidget *parent);

    PullAction action() const;
    QString remote() const;
    QString branch() const;
    /// Whether the action should be the default from now on.
    bool isNewDefault() const;

private:
    void check();

    RemoteBranchFields *m_source;
    QRadioButton *m_merge;
    QRadioButton *m_rebase;
    QRadioButton *m_fetchOnly;
    QCheckBox *m_default;
    QPushButton *m_accept;
};
