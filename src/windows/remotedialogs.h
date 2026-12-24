#pragma once

#include "git/request.h"
#include "repository/ref.h"
#include "repository/remote.h"

#include <QDialog>

class MainWindow;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

/// Asks which remote to fetch from, and whether to prune.
class FetchDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p remote is the one to suggest; null suggests all of them.
    FetchDialog(const Remotes &remotes, const Remote *remote, QWidget *parent);

    FetchOptions options() const;

private:
    QComboBox *m_remote;
    QCheckBox *m_prune;
};

/// Asks for the name and addresses of a new or existing remote.
class RemoteDialog : public QDialog
{
    Q_OBJECT

public:
    /// Adds a remote. @p others are those its name must not clash with.
    RemoteDialog(const QList<Remote> &others, QWidget *parent);
    /// Edits @p remote.
    RemoteDialog(const Remote &remote, const QList<Remote> &others, QWidget *parent);

    RemoteSettings settings() const;

private:
    void check();
    /// Why the settings can't be used, or empty.
    QString problem() const;

    QList<Remote> m_others;
    QLineEdit *m_name;
    QLineEdit *m_url;
    QLineEdit *m_pushUrl;
    QLabel *m_problem;
    QPushButton *m_accept;
};

/// Lists the remotes of the open repository, to add, edit and remove them.
class RemotesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RemotesDialog(MainWindow *window);

private:
    void load();
    void show(const Remotes &remotes);
    const Remote *selected() const;
    void updateButtons();
    void add();
    void edit(const Remote &remote);
    void remove(const Remote &remote);
    /// Asks, naming the remote branches that go too.
    void confirmRemoval(const Remote &remote, const Refs &refs);

    MainWindow *m_window;
    Remotes m_remotes;
    QTreeWidget *m_list;
    QPushButton *m_add;
    QPushButton *m_edit;
    QPushButton *m_remove;
    Request m_loading;
    /// The remote to select once the list has been read again.
    QString m_nextSelection;
};
