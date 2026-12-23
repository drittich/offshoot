#pragma once

#include "repository/status.h"

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

/// Asks how to stash the uncommitted changes, or explains that there is nothing to stash.
class StashDialog : public QDialog
{
    Q_OBJECT

public:
    StashDialog(const WorkingTreeStatus &status, QWidget *parent);

    /// May be empty.
    QString message() const;
    bool includeUntracked() const;

private:
    void check();

    bool m_hasTracked;
    bool m_hasUntracked;
    QLineEdit *m_message;
    QCheckBox *m_includeUntracked;
    QLabel *m_problem;
    QPushButton *m_accept;
};
