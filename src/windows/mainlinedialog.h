#pragma once

#include "repository/applycommit.h"
#include "repository/commit.h"

#include <QDialog>
#include <QList>

class QListWidget;

/// Asks which parent of a merge commit its changes are relative to.
class MainlineDialog : public QDialog
{
    Q_OBJECT

public:
    MainlineDialog(ApplyMode mode, const Commit &merge, const QList<Commit> &parents, QWidget *parent);

    /// The chosen parent's number, counted from 1.
    int mainline() const;

private:
    QListWidget *m_parents;
};
