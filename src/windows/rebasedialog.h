#pragma once

#include "repository/commit.h"
#include "repository/rebase.h"

#include <QDialog>

/// Shows what a rebase will move and where, before it starts. If uncommitted changes prevent it, says so instead.
class RebaseDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p rewrittenBranch is the remote branch at @p onto if commits were removed from it that the branch still has, or else empty.
    RebaseDialog(const QString &branch, const Commit &onto, const RebasePlan &plan, const QString &rewrittenBranch, QWidget *parent);
};
