#pragma once

#include "repository/ref.h"
#include "repository/revision.h"

#include <QObject>

#include <optional>

class MainWindow;

/**
 * Remembers which stash the Diff tab shows instead of the commit selected in the grid.
 *
 * Stashes aren't in the grid. Choosing one in the left panel selects the commit it was made on, and shows
 * the stash until the user selects anything else or it is gone.
 */
class ShownStash : public QObject
{
    Q_OBJECT

public:
    explicit ShownStash(MainWindow *window);

    /// Its number may be out of date.
    std::optional<Ref> stash() const;
    /// Goes back to showing what is selected in the grid.
    void clear();

Q_SIGNALS:
    /// The user chose a stash.
    void chosen();
    /// stash() is another one or none.
    void changed();

private:
    void choose(const Ref &stash);
    /// Ends showing the stash if another row than before is selected.
    void checkSelection();
    /// Ends showing a stash that a refresh no longer found.
    void checkExists(const Refs &refs);

    MainWindow *m_window;
    std::optional<Ref> m_stash;
    /// The last row that was selected. While the grid reads the history again, none is.
    std::optional<Revision> m_selected;
};
