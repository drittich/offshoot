#pragma once

#include "repository/commit.h"
#include "repository/repository.h"

#include <QDialog>

class QRadioButton;

/// What the user should know before a reset.
struct ResetEffects {
    Commit target;
    Head head;
    /// The commits that the branch, or a detached HEAD, no longer reaches.
    QList<Commit> leaving = {};
    /// Those of them that no other branch or tag reaches either.
    QList<Commit> lost = {};
    /// The files whose uncommitted contents a hard reset discards.
    QList<ChangedFile> discarded = {};
};

/// The discarded files, with the untracked ones marked.
QStringList discardedFileNames(const ResetEffects &effects);

/// Asks how to reset, and says what that does.
class ResetDialog : public QDialog
{
    Q_OBJECT

public:
    ResetDialog(const ResetEffects &effects, QWidget *parent);

    ResetMode mode() const;

private:
    QRadioButton *m_soft;
    QRadioButton *m_mixed;
    QRadioButton *m_hard;
};
