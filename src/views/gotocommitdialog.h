#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QDialog>

#include <memory>

class QLabel;
class QLineEdit;
class QPushButton;

/// Asks for a SHA or the name of a branch or tag, and stays open until it finds the commit.
class GoToCommitDialog : public QDialog
{
    Q_OBJECT

public:
    explicit GoToCommitDialog(const std::shared_ptr<Repository> &repository, QWidget *parent = nullptr);

Q_SIGNALS:
    /// The dialog has closed because it found this commit.
    void commitFound(const QString &id);

private:
    void find();
    void showProblem(const QString &text);

    std::shared_ptr<Repository> m_repository;
    QLineEdit *m_text;
    QLabel *m_problem;
    QPushButton *m_go;
    Request m_finding;
};
