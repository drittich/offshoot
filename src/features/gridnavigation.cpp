#include "features/features.h"

#include "app/commandregistry.h"
#include "views/gotocommitdialog.h"
#include "views/quicksearch.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>

#include <memory>

namespace
{
constexpr int shortIdLength = 7;

/// The commits that were selected, oldest first, and which of them the user is at.
class SelectionHistory
{
public:
    void clear()
    {
        m_ids.clear();
        m_position = -1;
    }

    /// Records a selection. The way forward is lost, unless it is the commit the user is at already.
    void add(const QString &id)
    {
        if (id == m_ids.value(m_position)) {
            return;
        }
        m_ids.resize(m_position + 1);
        m_ids << id;
        ++m_position;
    }

    /// Moves back (-1) or forward (1) and selects the commit there. Passes over commits that no longer exist.
    void go(int direction, RevisionGrid *grid)
    {
        const std::optional<Commit> selected = grid->selectedCommit();
        for (qsizetype next = nextPosition(direction, grid); next >= 0 && next < m_ids.size(); next += direction) {
            if (grid->mayShow(m_ids[next]) && !(selected && selected->id == m_ids[next])) {
                m_position = next;
                grid->selectCommit(m_ids[next]);
                return;
            }
        }
    }

    bool canGo(int direction, const RevisionGrid *grid) const
    {
        const qsizetype next = nextPosition(direction, grid);
        return next >= 0 && next < m_ids.size();
    }

private:
    qsizetype nextPosition(int direction, const RevisionGrid *grid) const
    {
        // After going somewhere that the filter hides, the way back leads to the commit selected last.
        const bool isElsewhere = !grid->selectedCommit() && grid->missingCommit() != m_ids.value(m_position);
        return direction < 0 && isElsewhere ? m_position : m_position + direction;
    }

    QStringList m_ids;
    qsizetype m_position = -1;
};

void askForCommit(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    auto *dialog = new GoToCommitDialog(window->repository(), window);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(dialog, &GoToCommitDialog::commitFound, grid, [grid](const QString &id) {
        grid->selectCommit(id);
        grid->setFocus(Qt::ShortcutFocusReason);
    });
    dialog->open();
}

void addFamilyCommands(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    const auto addParent = [=](const QString &id, const QString &text, const QKeySequence &shortcut, QString (*parent)(const QStringList &)) {
        window->commands()->add({
            .id = id,
            .text = text,
            .icon = {},
            .shortcuts = {shortcut},
            .panel = grid,
            .menu = MenuId::Navigate,
            .section = 20,
            .run = [=] { grid->selectCommit(parent(grid->selectedCommit()->parents)); },
            .isAvailable =
                [grid] {
                    const std::optional<Commit> commit = grid->selectedCommit();
                    return commit && !commit->parents.isEmpty();
                },
        });
    };
    const auto first = [](const QStringList &parents) {
        return parents.first();
    };
    const auto last = [](const QStringList &parents) {
        return parents.last();
    };
    addParent(QStringLiteral("grid.parent"), i18nc("@action", "Go to &Parent"), Qt::CTRL | Qt::Key_P, first);
    window->commands()->add({
        .id = QStringLiteral("grid.child"),
        .text = i18nc("@action", "Go to C&hild"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_N},
        .panel = grid,
        .menu = MenuId::Navigate,
        .section = 20,
        .run = [grid] { grid->selectCommit(grid->nearestChild()->id); },
        .isAvailable = [grid] { return grid->nearestChild().has_value(); },
    });
    addParent(QStringLiteral("grid.firstParent"), i18nc("@action", "Go to &First Parent"), Qt::CTRL | Qt::Key_Left, first);
    addParent(QStringLiteral("grid.lastParent"), i18nc("@action", "Go to L&ast Parent"), Qt::CTRL | Qt::Key_Right, last);
}

void addHistoryCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    RevisionGrid *grid = window->revisionGrid();
    const auto history = std::make_shared<SelectionHistory>();
    const auto addGo = [=](const QString &id, const QString &text, const QString &icon, const QKeySequence &shortcut, int direction) {
        commands->add({
            .id = id,
            .text = text,
            .icon = icon,
            .shortcuts = {shortcut},
            .menu = MenuId::Navigate,
            .section = 30,
            .run = [=] { history->go(direction, grid); },
            .isAvailable = [=] { return history->canGo(direction, grid); },
        });
    };
    addGo(QStringLiteral("navigate.back"), i18nc("@action to the commit selected before", "&Back"), QStringLiteral("go-previous"), Qt::ALT | Qt::Key_Left, -1);
    addGo(QStringLiteral("navigate.forward"), i18nc("@action", "F&orward"), QStringLiteral("go-next"), Qt::ALT | Qt::Key_Right, 1);

    QObject::connect(window, &MainWindow::repositoryChanged, commands, [=] {
        history->clear();
        commands->updateAvailability();
    });
    QObject::connect(grid, &RevisionGrid::missingCommitChanged, commands, &CommandRegistry::updateAvailability);
    QObject::connect(grid, &RevisionGrid::selectedCommitChanged, commands, [=] {
        if (const std::optional<Commit> commit = grid->selectedCommit()) {
            history->add(commit->id);
            commands->updateAvailability();
        }
    });
}

void addSearchCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    QuickSearch *search = window->revisionGrid()->quickSearch();
    const auto addFind = [=](const QString &id, const QString &text, const QKeySequence &shortcut, void (QuickSearch::*find)()) {
        commands->add({
            .id = id,
            .text = text,
            .icon = {},
            .shortcuts = {shortcut},
            .panel = window->revisionGrid(),
            .menu = MenuId::Navigate,
            .section = 40,
            .run = [=] { (search->*find)(); },
            .isAvailable = [search] { return search->hasText(); },
        });
    };
    addFind(QStringLiteral("grid.nextMatch"), i18nc("@action of the text typed in the grid", "&Next Match"), Qt::ALT | Qt::Key_Down, &QuickSearch::findNext);
    addFind(QStringLiteral("grid.previousMatch"), i18nc("@action", "Pre&vious Match"), Qt::ALT | Qt::Key_Up, &QuickSearch::findPrevious);
    QObject::connect(search, &QuickSearch::hasTextChanged, commands, &CommandRegistry::updateAvailability);
}

void addDateCommand(MainWindow *window)
{
    const auto settings = [] {
        return KSharedConfig::openConfig()->group(QStringLiteral("Revision Grid"));
    };
    constexpr char key[] = "RelativeDates";
    RevisionGrid *grid = window->revisionGrid();
    QAction *action = window->commands()->add({
        .id = QStringLiteral("view.relativeDates"),
        .text = i18nc("@action", "Show Relative &Dates"),
        .icon = {},
        .shortcuts = {},
        .menu = MenuId::View,
        .section = 40,
        .run = [] {},
        .isAvailable = {},
    });
    action->setCheckable(true);
    action->setChecked(settings().readEntry(key, true));
    grid->setRelativeDates(action->isChecked());
    QObject::connect(action, &QAction::toggled, grid, [=](bool checked) {
        grid->setRelativeDates(checked);
        settings().writeEntry(key, checked);
    });
}
}

void addGridNavigation(MainWindow *window)
{
    RevisionGrid *grid = window->revisionGrid();
    QObject::connect(grid, &RevisionGrid::commitNotFound, window, [window](const QString &id) {
        window->showError(i18n("Commit %1 is not in the list because no branch or tag leads to it.", id.first(shortIdLength)));
    });
    window->commands()->add({
        .id = QStringLiteral("navigate.goToCommit"),
        .text = i18nc("@action", "&Go to Commit…"),
        .icon = QStringLiteral("go-jump"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_G},
        .menu = MenuId::Navigate,
        .section = 10,
        .run = [window] { askForCommit(window); },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
    window->commands()->add({
        .id = QStringLiteral("navigate.currentCommit"),
        .text = i18nc("@action the commit that is checked out", "Go to C&urrent Commit"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_C},
        .menu = MenuId::Navigate,
        .section = 10,
        .run =
            [window, grid] {
                grid->selectCommit(window->head().commit);
                grid->setFocus(Qt::ShortcutFocusReason);
            },
        .isAvailable = [window] { return !window->head().commit.isEmpty(); },
    });
    addFamilyCommands(window);
    addHistoryCommands(window);
    addSearchCommands(window);
    addDateCommand(window);
}
