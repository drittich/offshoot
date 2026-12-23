#pragma once

#include "repository/commit.h"
#include "repository/revision.h"

#include <QList>
#include <QObject>
#include <QString>

#include <optional>

class MainWindow;
class QAction;

/// Decides which two states the Diff tab compares, and has the commands that choose them.
class CompareCommits : public QObject
{
    Q_OBJECT

public:
    struct Side {
        Revision revision;
        QString name;
    };
    struct Sides {
        Side base;
        Side target;
    };

    explicit CompareCommits(MainWindow *window);

    /// What to compare, if the user has selected two rows or used a command. Otherwise the selection alone decides what to show.
    std::optional<Sides> sides() const;

    QAction *swapAction() const;
    QAction *stopAction() const;

    /// Goes back to showing the selected commit.
    void stop();

Q_SIGNALS:
    /// The sides or the grid's selection have changed, or may have after a refresh.
    void changed();
    /// The user used a command to compare, and expects to see the result.
    void requested();

private:
    void addCommands();
    void followSelection();
    void reset();
    void compare(const Side &base, const Side &target);
    void toggleBase();
    void swap();
    void update();
    Side sideFor(const Revision &revision) const;

    MainWindow *m_window;
    /// The commit marked as the base, kept even while the grid doesn't show it.
    std::optional<Side> m_base;
    /// The selection that the two members below are about. Another selection ends them; a refresh doesn't.
    QList<Revision> m_selection;
    /// Set by a command. It wins over the selection.
    std::optional<Sides> m_chosen;
    bool m_isSwapped = false;
    QAction *m_swap = nullptr;
    QAction *m_stop = nullptr;
};
