#include "features/shownstash.h"

#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <algorithm>
#include <utility>

ShownStash::ShownStash(MainWindow *window)
    : QObject(window)
    , m_window(window)
{
    const RefsTree *tree = window->refsTree();
    const RevisionGrid *grid = window->revisionGrid();
    connect(tree, &RefsTree::stashChosen, this, &ShownStash::choose);
    connect(tree, &RefsTree::commitChosen, this, &ShownStash::clear);
    connect(tree, &RefsTree::loaded, this, &ShownStash::checkExists);
    connect(grid, &RevisionGrid::rowClicked, this, &ShownStash::clear);
    connect(grid, &RevisionGrid::selectedCommitChanged, this, &ShownStash::checkSelection);
    connect(window, &MainWindow::repositoryChanged, this, [this] {
        m_stash.reset();
        m_selected.reset();
    });
}

std::optional<Ref> ShownStash::stash() const
{
    return m_stash;
}

void ShownStash::choose(const Ref &stash)
{
    m_stash = stash;
    m_window->revisionGrid()->selectCommit(stash.base);
    Q_EMIT changed();
    Q_EMIT chosen();
}

void ShownStash::clear()
{
    if (std::exchange(m_stash, std::nullopt)) {
        Q_EMIT changed();
    }
}

void ShownStash::checkSelection()
{
    const std::optional<Revision> selected = m_window->revisionGrid()->selectedRevision();
    if (!selected) {
        return;
    }
    if (m_stash && selected != m_selected && *selected != Revision(m_stash->base)) {
        m_stash.reset(); // Whoever shows the selected row hears of it from the grid.
    }
    m_selected = selected;
}

void ShownStash::checkExists(const Refs &refs)
{
    const bool exists = std::ranges::any_of(refs.all, [this](const Ref &ref) {
        return m_stash && ref.kind == Ref::Kind::Stash && ref.commit == m_stash->commit;
    });
    if (!exists) {
        clear();
    }
}
