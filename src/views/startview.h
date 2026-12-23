#pragma once

#include <QStringList>
#include <QWidget>

class QLabel;
class QListWidget;

/// What the main window shows while no repository is open: the recent repositories to choose from.
class StartView : public QWidget
{
    Q_OBJECT

public:
    explicit StartView(QWidget *parent = nullptr);

    /// Lists these repository roots in the given order.
    void setRepositories(const QStringList &roots);

Q_SIGNALS:
    /// The user chose a repository from the list.
    void repositoryChosen(const QString &root);

private:
    QLabel *m_heading;
    QListWidget *m_list;
    QLabel *m_hint;
};
