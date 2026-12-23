#pragma once

#include "repository/ref.h"

#include <QDialog>

class QCheckBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

/// Where a new branch or tag will be.
struct RefTarget {
    QString commit;
    QString shortId;
    /// What the user chose: the commit's subject, or the name of a ref that leads to it.
    QString description;
};

/// Asks for the name of a branch or tag, and explains why a name can't be used.
class RefNameDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p existing are the refs the name must not clash with.
    RefNameDialog(Ref::Kind kind, const QList<Ref> &existing, QWidget *parent);

    QString name() const;
    void setName(const QString &name);

protected:
    /// Where to add more fields. The name comes first.
    QFormLayout *form() const;
    void setAcceptText(const QString &text, const QString &icon);
    /// Adds a line showing which commit this is about.
    void addTarget(const RefTarget &target);
    /// Why the other fields can't be used, or empty. Call check() when it changes.
    virtual QString otherProblem() const;
    /// Whether the name is used at all. If not, its field is greyed out and may hold anything.
    void setNameNeeded(bool needed);
    void check();

private:
    Ref::Kind m_kind;
    QList<Ref> m_existing;
    QFormLayout *m_form;
    QLineEdit *m_name;
    QLabel *m_problem;
    QPushButton *m_accept;
    bool m_nameNeeded = true;
};

class CreateBranchDialog : public RefNameDialog
{
    Q_OBJECT

public:
    CreateBranchDialog(const RefTarget &target, const QList<Ref> &existing, bool canCheckOut, QWidget *parent);

    bool checkOut() const;

private:
    QCheckBox *m_checkOut = nullptr;
};

class RenameBranchDialog : public RefNameDialog
{
    Q_OBJECT

public:
    RenameBranchDialog(const Ref &branch, const QList<Ref> &existing, QWidget *parent);

protected:
    QString otherProblem() const override;

private:
    QString m_oldName;
};

class CreateTagDialog : public RefNameDialog
{
    Q_OBJECT

public:
    CreateTagDialog(const RefTarget &target, const QList<Ref> &existing, QWidget *parent);

    /// Empty for a lightweight tag.
    QString message() const;

protected:
    QString otherProblem() const override;

private:
    QCheckBox *m_annotated;
    QPlainTextEdit *m_message;
};
