#include "features/comparecommits.h"

#include "app/commandregistry.h"
#include "views/revisiongrid.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QAction>

#include <utility>

CompareCommits::CompareCommits(MainWindow *window)
    : QObject(window)
    , m_window(window)
{
    addCommands();
    connect(window->revisionGrid(), &RevisionGrid::selectionChanged, this, &CompareCommits::followSelection);
    connect(window, &MainWindow::repositoryChanged, this, &CompareCommits::reset);
}

std::optional<CompareCommits::Sides> CompareCommits::sides() const
{
    std::optional<Sides> sides = m_chosen;
    if (!sides) {
        const QList<Revision> selected = m_window->revisionGrid()->selectedRevisions();
        if (selected.size() != 2) {
            return {};
        }
        sides = Sides{sideFor(selected.first()), sideFor(selected.last())};
    }
    if (m_isSwapped) {
        std::swap(sides->base, sides->target);
    }
    return sides;
}

QAction *CompareCommits::swapAction() const
{
    return m_swap;
}

QAction *CompareCommits::stopAction() const
{
    return m_stop;
}

CompareCommits::Side CompareCommits::sideFor(const Revision &revision) const
{
    switch (revision.kind) {
    case Revision::Kind::WorkingDirectory:
        return {revision, i18nc("@item uncommitted changes", "Working directory")};
    case Revision::Kind::Index:
        return {revision, i18nc("@item uncommitted changes", "Commit index")};
    case Revision::Kind::Commit:
    case Revision::Kind::Empty:
        break;
    }
    const std::optional<Commit> commit = m_window->revisionGrid()->findCommit(revision.commit);
    return {revision, commit ? i18nc("@item short commit hash, subject", "%1 %2", commit->shortId, commit->subject) : revision.commit.first(7)};
}

void CompareCommits::followSelection()
{
    const QList<Revision> selected = m_window->revisionGrid()->selectedRevisions();
    // While a refresh replaces the rows, nothing is selected for a moment.
    if (!selected.isEmpty() && selected != m_selection) {
        m_selection = selected;
        m_chosen.reset();
        m_isSwapped = false;
    }
    update();
}

void CompareCommits::reset()
{
    m_base.reset();
    m_window->revisionGrid()->setComparisonBase({});
    m_selection.clear();
    m_chosen.reset();
    m_isSwapped = false;
    update();
}

void CompareCommits::update()
{
    m_window->commands()->updateAvailability();
    Q_EMIT changed();
}

void CompareCommits::compare(const Side &base, const Side &target)
{
    m_chosen = Sides{base, target};
    m_isSwapped = false;
    update();
    Q_EMIT requested();
}

void CompareCommits::toggleBase()
{
    const Side selected = sideFor(*m_window->revisionGrid()->selectedRevision());
    if (m_base && m_base->revision == selected.revision) {
        m_base.reset();
    } else {
        m_base = selected;
    }
    m_window->revisionGrid()->setComparisonBase(m_base ? m_base->revision.commit : QString());
    m_window->commands()->updateAvailability();
}

void CompareCommits::swap()
{
    m_isSwapped = !m_isSwapped;
    update();
}

void CompareCommits::stop()
{
    m_isSwapped = false;
    if (std::exchange(m_chosen, {})) {
        update();
    } else {
        RevisionGrid *grid = m_window->revisionGrid();
        grid->selectRevision(*grid->selectedRevision());
    }
}

void CompareCommits::addCommands()
{
    CommandRegistry *commands = m_window->commands();
    RevisionGrid *grid = m_window->revisionGrid();
    constexpr int section = 70;
    const auto isComparing = [this] {
        return sides().has_value();
    };

    commands->add({
        .id = QStringLiteral("compare.workingDirectory"),
        .text = i18nc("@action", "Compare to Wor&king Directory"),
        .icon = QStringLiteral("vcs-diff"),
        .shortcuts = {Qt::CTRL | Qt::Key_D},
        .panel = grid,
        .menu = MenuId::Commit,
        .section = section,
        .run = [this, grid] { compare(sideFor(*grid->selectedRevision()), sideFor(Revision::Kind::WorkingDirectory)); },
        .isAvailable = [this, grid] { return grid->selectedCommit() && m_window->repository() && m_window->repository()->hasWorkTree(); },
    });

    QAction *mark = commands->add({
        .id = QStringLiteral("compare.selectBase"),
        .text = i18nc("@option:check", "Se&lect as Comparison Base"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_L},
        .panel = grid,
        .menu = MenuId::Commit,
        .section = section,
        .run = [this] { toggleBase(); },
        .isAvailable = [grid] { return grid->selectedCommit().has_value(); },
    });
    mark->setCheckable(true);
    const auto updateMark = [this, grid, mark] {
        mark->setChecked(m_base && grid->selectedRevision() == m_base->revision);
    };
    connect(this, &CompareCommits::changed, mark, updateMark);
    connect(mark, &QAction::triggered, mark, updateMark);

    commands->add({
        .id = QStringLiteral("compare.toBase"),
        .text = i18nc("@action", "Comp&are to Base"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_R},
        .panel = grid,
        .menu = MenuId::Commit,
        .section = section,
        .run = [this, grid] { compare(*m_base, sideFor(*grid->selectedRevision())); },
        .isAvailable =
            [this, grid] {
                const std::optional<Revision> selected = grid->selectedRevision();
                return m_base && selected && *selected != m_base->revision;
            },
    });
    m_swap = commands->add({
        .id = QStringLiteral("compare.swap"),
        .text = i18nc("@action", "Swap Base a&nd Target"),
        .icon = QStringLiteral("exchange-positions"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = section,
        .run = [this] { swap(); },
        .isAvailable = isComparing,
    });
    m_stop = commands->add({
        .id = QStringLiteral("compare.stop"),
        .text = i18nc("@action", "Stop Com&paring"),
        .icon = QStringLiteral("dialog-close"),
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = section,
        .run = [this] { stop(); },
        .isAvailable = isComparing,
    });
}
