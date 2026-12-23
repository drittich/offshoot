#pragma once

#include "repository/commit.h"
#include "repository/rebase.h"

#include <QDialog>

/// Shows what a rebase will move and where, before it starts. If uncommitted changes prevent it, says so instead.
class RebaseDialog : public QDialog
{
    Q_OBJECT

public:
    RebaseDialog(const QString &branch, const Commit &onto, const RebasePlan &plan, QWidget *parent);
};
