#include "views/revisiongrid.h"

#include "views/graphcolumn.h"
#include "views/quicksearch.h"
#include "views/reflabels.h"
#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QSet>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdlib>
#include <utility>

RevisionGrid::RevisionGrid(QWidget *parent)
    : QWidget(parent)
    , m_model(new RevisionModel(this))
    , m_view(new QTreeView)
    , m_quickSearch(new QuickSearch(m_view, m_model))
    , m_emptyMessage(new QLabel)
    , m_layout(new QVBoxLayout(this))
{
    m_view->setObjectName(QStringLiteral("revisionGrid"));
    m_view->setAccessibleName(i18n("Commits"));
    m_view->setModel(m_model);
    m_view->setItemDelegateForColumn(RevisionModel::MessageColumn, new RefLabelDelegate(m_view));
    m_view->setRootIsDecorated(false);
    m_view->setItemsExpandable(false);
    m_view->setUniformRowHeights(true);
    m_view->setAllColumnsShowFocus(true);
    m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);

    QHeaderView *header = m_view->header();
    header->setStretchLastSection(false);
    header->setSectionResizeMode(RevisionModel::MessageColumn, QHeaderView::Stretch);
    sizeColumns();
    new GraphColumn(m_view);

    m_emptyMessage->setAlignment(Qt::AlignCenter);
    m_emptyMessage->setWordWrap(true);
    m_emptyMessage->setAttribute(Qt::WA_TransparentForMouseEvents); // The rows for uncommitted work are beside it.

    m_emptyMessage->hide();
    (new QVBoxLayout(m_view->viewport()))->addWidget(m_emptyMessage);

    m_layout->setContentsMargins({});
    m_layout->setSpacing(0);
    m_layout->addWidget(m_view, 1);
    setFocusProxy(m_view);

    connect(m_model, &QAbstractItemModel::modelReset, this, [this] {
        m_selectionOrder.clear();
    });
    connect(this, &RevisionGrid::selectedCommitChanged, this, &RevisionGrid::selectionChanged);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RevisionGrid::updateSelectionOrder);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_view, &QTreeView::clicked, this, &RevisionGrid::rowClicked);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &, int first) {
        selectWanted(first);
    });
    connect(this, &RevisionGrid::selectedCommitChanged, this, [this] {
        const std::optional<Commit> selected = selectedCommit();
        m_model->setHighlightedAuthor(selected ? selected->author : QString());
    });
}

RevisionGrid::Place RevisionGrid::currentPlace() const
{
    Place place;
    if (m_selected.isValid()) {
        place.selected = selectedRevisions();
        place.latest = selectedRevision();
        place.selectionIsVisible = isInView(m_selected);
    }
    place.visible = scrolledRevisions();
    return place;
}

QList<Revision> RevisionGrid::scrolledRevisions() const
{
    QList<Revision> revisions;
    if (m_view->verticalScrollBar()->value() > 0) {
        for (QModelIndex index = m_view->indexAt(QPoint(0, 0)); isInView(index); index = m_view->indexBelow(index)) {
            revisions << m_model->revisionAt(index.row());
        }
    }
    return revisions;
}

int RevisionGrid::rowOf(const Revision &revision) const
{
    if (!revision.isUncommitted()) {
        return m_model->rowOf(revision.commit);
    }
    for (int row = 0; row < m_model->uncommittedRowCount(); ++row) {
        if (m_model->revisionAt(row) == revision) {
            return row;
        }
    }
    return -1;
}

bool RevisionGrid::isInView(const QModelIndex &index) const
{
    return index.isValid() && m_view->viewport()->rect().intersects(m_view->visualRect(index));
}

bool RevisionGrid::placeHasArrived() const
{
    const auto newRow = [this](const Revision &revision) -> qsizetype {
        if (revision.isUncommitted()) {
            return rowOf(revision); // These rows are always there.
        }
        const auto found = m_foundRows.constFind(revision.commit);
        return found == m_foundRows.constEnd() ? -1 : m_model->uncommittedRowCount() + *found;
    };
    const auto hasArrived = [this, &newRow](int oldRow) {
        return newRow(m_model->revisionAt(oldRow)) >= 0;
    };
    // This runs for every batch of commits, and the selection can be large. Usually the lowest row arrives last.
    if (m_selected.isValid() && !m_selectionOrder.isEmpty()
        && !(hasArrived(std::ranges::max(m_selectionOrder)) && std::ranges::all_of(m_selectionOrder, hasArrived))) {
        return false;
    }
    const QList<Revision> visible = scrolledRevisions();
    if (visible.isEmpty()) {
        return true;
    }
    // With a page below it, the first row in view can be scrolled to where it was.
    const qsizetype top = newRow(visible.first());
    return top >= 0 && top + visible.size() <= m_model->uncommittedRowCount() + m_found.size();
}

void RevisionGrid::restoreSelection(const Place &place)
{
    QStringList commits;
    commits.reserve(place.selected.size());
    for (const Revision &revision : place.selected) {
        commits << revision.commit; // Empty for uncommitted work.
    }
    QList<int> order = m_model->rowsOf(commits);
    for (qsizetype i = 0; i < order.size(); ++i) {
        if (place.selected[i].isUncommitted()) {
            order[i] = rowOf(place.selected[i]);
        }
    }
    order.removeAll(-1);
    if (!order.isEmpty()) {
        // As few ranges as possible, because the view looks through all of them again and again.
        QList<int> sorted = order;
        std::ranges::sort(sorted);
        QItemSelection rows;
        for (qsizetype first = 0, last = 0; first < sorted.size(); first = ++last) {
            while (last + 1 < sorted.size() && sorted[last + 1] == sorted[last] + 1) {
                ++last;
            }
            rows.append(QItemSelectionRange(m_model->index(sorted[first], 0), m_model->index(sorted[last], 0)));
        }
        // Otherwise each step would be reported as another commit being selected.
        const QScopedValueRollback restoring(m_isRestoring, true);
        const int latest = place.latest ? rowOf(*place.latest) : -1;
        QItemSelectionModel *selection = m_view->selectionModel();
        selection->select(rows, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        selection->setCurrentIndex(m_model->index(latest >= 0 ? latest : order.last(), 0), QItemSelectionModel::NoUpdate);
        m_selectionOrder = order;
    }
    updateSelectedCommit();
}

void RevisionGrid::restoreScrolling(const Place &place)
{
    for (qsizetype distance = 0; distance < place.visible.size(); ++distance) {
        if (const int row = rowOf(place.visible[distance]); row >= 0) {
            m_view->scrollTo(m_model->index(std::max(0, row - int(distance)), 0), QAbstractItemView::PositionAtTop);
            return;
        }
    }
    m_view->scrollToTop();
    if (place.selectionIsVisible || !place.visible.isEmpty()) {
        m_view->scrollTo(m_selected);
    }
}

void RevisionGrid::addBar(QWidget *bar)
{
    m_layout->insertWidget(m_layout->count() - 1, bar);
}

void RevisionGrid::clear()
{
    m_history.cancel();
    m_isLoading = false;
    m_repository.reset();
    m_wanted.clear();
    m_found.clear();
    m_foundRows.clear();
    m_quickSearch->reset();
    m_refs = {};
    m_model->clear();
    m_model->setRefs({});
    m_model->setStatus({});
    Q_EMIT selectedCommitChanged();
    showMessage({}, {});
    setMissingCommit({});
    m_filter = {};
    Q_EMIT filterChanged();
}

const HistoryFilter &RevisionGrid::filter() const
{
    return m_filter;
}

void RevisionGrid::setFilter(const HistoryFilter &filter)
{
    if (filter == m_filter) {
        return;
    }
    m_filter = filter;
    showRefs();
    if (m_repository) {
        if (!m_missing.isEmpty()) {
            m_wanted = m_missing;
            m_wantedByUser = true;
        } else if (const std::optional<Commit> selected = selectedCommit(); selected && m_wanted.isEmpty()) {
            m_wanted = selected->id;
            m_wantedByUser = false;
        }
        setMissingCommit({});
        // The old rows would seem to be what the new filter found.
        const std::optional<Revision> selected = selectedRevision();
        resetRows();
        if (selected && selected->isUncommitted()) {
            selectRevision(*selected);
        } else {
            Q_EMIT selectedCommitChanged();
        }
        showMessage(QStringLiteral("searchingMessage"), i18n("Reading the history…"));
        startLoading();
    }
    Q_EMIT filterChanged();
}

void RevisionGrid::setRefs(const Refs &refs)
{
    m_refs = refs;
    showRefs();
}

void RevisionGrid::setRelativeDates(bool relative)
{
    m_model->setRelativeDates(relative);
}

void RevisionGrid::showRefs()
{
    QList<Ref> shown = m_refs.all;
    shown.removeIf([this](const Ref &ref) {
        return (ref.kind == Ref::Kind::RemoteBranch && !m_filter.showsRemoteBranches) || (ref.kind == Ref::Kind::Tag && !m_filter.showsTags);
    });
    m_model->setRefs(shown);
}

void RevisionGrid::setComparisonBase(const QString &id)
{
    m_model->setComparisonBase(id);
}

void RevisionGrid::showMessage(const QString &name, const QString &text)
{
    m_emptyMessage->setObjectName(name);
    m_emptyMessage->setText(text);
    m_emptyMessage->setVisible(!text.isEmpty());
}

const QString &RevisionGrid::missingCommit() const
{
    return m_missing;
}

void RevisionGrid::setMissingCommit(const QString &id)
{
    if (m_missing != id) {
        m_missing = id;
        Q_EMIT missingCommitChanged();
    }
}

void RevisionGrid::setStatus(const std::optional<WorkingTreeStatus> &status)
{
    m_model->setStatus(status);
}

void RevisionGrid::selectRevision(const Revision &revision)
{
    if (revision.kind == Revision::Kind::Commit) {
        selectCommit(revision.commit);
        return;
    }
    if (const int row = rowOf(revision); row >= 0) {
        selectRow(row);
    }
}

void RevisionGrid::selectRow(int row)
{
    const QModelIndex index = m_model->index(row, 0);
    m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    m_view->scrollTo(index);
}

void RevisionGrid::selectCommit(const QString &id)
{
    setMissingCommit({});
    m_wanted = id;
    m_wantedByUser = true;
    selectWanted(0);
    if (!m_wanted.isEmpty() && (m_isLoading || m_filter.isActive())) {
        // Until it arrives, the previous selection would be misleading.
        m_view->clearSelection();
    }
    if (m_rowsAreOld) {
        // These rows are about to be replaced, and the selection with them.
        m_wanted = id;
    } else if (!m_isLoading) {
        const QString missing = std::exchange(m_wanted, {});
        if (m_filter.isActive()) {
            setMissingCommit(missing);
        } else if (!missing.isEmpty()) {
            Q_EMIT commitNotFound(missing);
        }
    }
}

void RevisionGrid::selectWanted(int from)
{
    if (m_wanted.isEmpty()) {
        return;
    }
    if (const int row = m_model->rowOf(m_wanted, from); row >= 0) {
        m_wanted.clear();
        selectRow(row);
    }
}

void RevisionGrid::load(const std::shared_ptr<Repository> &repository, const Head &head)
{
    m_repository = repository;
    m_head = head;
    startLoading();
}

void RevisionGrid::showCommits(const QList<Commit> &commits, const QString &selected, const QString &message)
{
    m_history.cancel();
    m_isLoading = false;
    m_rowsAreOld = true;
    m_head = {.branch = {}, .commit = selected, .shortCommit = {}};
    if (commits.isEmpty()) {
        m_rowsAreOld = false;
        resetRows();
        m_model->finish();
        showMessage(QStringLiteral("noCommitsMessage"), message);
        Q_EMIT selectedCommitChanged();
        return;
    }
    showRows(commits);
    m_model->finish();
    m_wanted.clear();
    if (!m_selected.isValid()) {
        selectRow(0);
    }
}

void RevisionGrid::resetRows()
{
    m_model->clear();
    if (m_repository && m_repository->hasWorkTree()) {
        m_model->addUncommittedRows(m_head.commit);
    }
    // The message is centred in what these rows leave free.
    const int rowHeight = m_view->visualRect(m_model->index(0, 0)).height();
    m_view->viewport()->layout()->setContentsMargins(0, m_model->uncommittedRowCount() * rowHeight, 0, 0);
}

void RevisionGrid::startLoading()
{
    m_rowsAreOld = true;
    m_isLoading = true;
    m_found.clear();
    m_foundRows.clear();
    m_history = m_repository->loadHistory(
        m_head,
        m_filter,
        [this](const QList<Commit> &commits) {
            if (!m_rowsAreOld) {
                showRows(commits);
                return;
            }
            const bool isRefresh = m_model->rowCount() > m_model->uncommittedRowCount();
            if (isRefresh) {
                for (qsizetype i = 0; i < commits.size(); ++i) {
                    m_foundRows.insert(commits[i].id, m_found.size() + i);
                }
            }
            m_found += commits;
            if (!m_filter.omitsParents() && (!isRefresh || placeHasArrived())) {
                showRows(std::exchange(m_found, {}));
            }
        },
        [this](const std::expected<void, GitError> &result) {
            if (!m_found.isEmpty()) {
                showRows(std::exchange(m_found, {}));
            }
            if (!m_rowsAreOld) {
                m_model->finish();
            }
            m_isLoading = false;
            const QString missing = std::exchange(m_wanted, {});
            if (!result) {
                m_rowsAreOld = false;
                if (m_model->rowCount() == 0) {
                    showMessage({}, {});
                }
                Q_EMIT loadFailed(result.error());
                return;
            }
            if (std::exchange(m_rowsAreOld, false)) {
                const std::optional<Revision> selected = selectedRevision();
                resetRows();
                m_model->finish();
                if (m_filter.isActive()) {
                    showMessage(QStringLiteral("noMatchesMessage"), i18n("No commits match the filter."));
                } else {
                    showMessage(QStringLiteral("emptyRepositoryMessage"),
                                i18n("This repository has no commits yet.\nThe history will appear here after the first commit."));
                }
                if (selected && selected->isUncommitted()) {
                    selectRevision(*selected);
                } else {
                    Q_EMIT selectedCommitChanged();
                }
            }
            if (m_selected.isValid()) {
                return;
            }
            if (m_wantedByUser && !missing.isEmpty()) {
                if (m_filter.isActive()) {
                    setMissingCommit(missing);
                    return;
                }
                Q_EMIT commitNotFound(missing);
            }
            // The commit selected before is gone.
            m_wanted = m_head.commit;
            selectWanted(0);
            const int firstCommit = m_model->uncommittedRowCount();
            if (m_head.commit.isEmpty()) {
                selectRevision(Revision::Kind::WorkingDirectory);
            } else if (!std::exchange(m_wanted, {}).isEmpty() && m_model->rowCount() > firstCommit) {
                selectRow(firstCommit); // The filter leaves out HEAD too.
            }
        });
}

void RevisionGrid::showRows(const QList<Commit> &commits)
{
    const bool first = std::exchange(m_rowsAreOld, false);
    Place place;
    if (first) {
        place = currentPlace();
        if (!place.selected.isEmpty()) {
            m_wanted.clear(); // It was found in the old rows already.
        } else if (m_wanted.isEmpty()) {
            m_wanted = m_head.commit;
            m_wantedByUser = false;
        }
        m_foundRows.clear();
        resetRows();
        showMessage({}, {});
    }
    m_model->append(commits);
    if (first && !place.selected.isEmpty()) {
        restoreSelection(place);
        if (m_selected.isValid()) {
            restoreScrolling(place);
        } else {
            m_wanted = m_head.commit;
            m_wantedByUser = false;
            selectWanted(0);
        }
    }
    if (first && !m_selected.isValid()) {
        Q_EMIT selectedCommitChanged();
    }
}

std::optional<Revision> RevisionGrid::selectedRevision() const
{
    return m_selected.isValid() ? std::optional(m_model->revisionAt(m_selected.row())) : std::nullopt;
}

std::optional<Commit> RevisionGrid::selectedCommit() const
{
    if (!m_selected.isValid() || m_selected.row() < m_model->uncommittedRowCount()) {
        return {};
    }
    return m_model->commitAt(m_selected.row());
}

QList<Revision> RevisionGrid::selectedRevisions() const
{
    QList<Revision> revisions;
    revisions.reserve(m_selectionOrder.size());
    for (const int row : m_selectionOrder) {
        revisions << m_model->revisionAt(row);
    }
    return revisions;
}

QList<Commit> RevisionGrid::childrenOf(const QString &id) const
{
    return m_model->childrenOf(id);
}

QList<Revision> RevisionGrid::selectedParents() const
{
    const Revision selected = selectedRevision().value_or(Revision());
    switch (selected.kind) {
    case Revision::Kind::WorkingDirectory:
        return {Revision::Kind::Index};
    case Revision::Kind::Index:
        return m_head.commit.isEmpty() ? QList<Revision>() : QList<Revision>{m_head.commit};
    case Revision::Kind::Commit:
        break;
    case Revision::Kind::Empty:
        return {};
    }
    const QStringList &parents = m_model->commitAt(m_selected.row()).parents;
    return {parents.begin(), parents.end()};
}

std::optional<Revision> RevisionGrid::nearestChild() const
{
    const Revision selected = selectedRevision().value_or(Revision());
    if (selected.kind == Revision::Kind::Index) {
        return Revision::Kind::WorkingDirectory;
    }
    if (selected.kind != Revision::Kind::Commit) {
        return {};
    }
    if (const int row = m_model->nearestChild(m_selected.row()); row >= 0) {
        return m_model->revisionAt(row);
    }
    const bool leadsToIndex = selected.commit == m_head.commit && m_model->uncommittedRowCount() > 0;
    return leadsToIndex ? std::optional<Revision>(Revision::Kind::Index) : std::nullopt;
}

QuickSearch *RevisionGrid::quickSearch() const
{
    return m_quickSearch;
}

bool RevisionGrid::mayShow(const Revision &revision) const
{
    return m_isLoading || m_filter.isActive() || rowOf(revision) >= 0;
}

std::optional<Commit> RevisionGrid::findCommit(const QString &id) const
{
    const int row = m_model->rowOf(id);
    return row < 0 ? std::nullopt : std::optional(m_model->commitAt(row));
}

void RevisionGrid::updateSelectionOrder()
{
    QSet<int> selected;
    const QItemSelection ranges = m_view->selectionModel()->selection();
    for (const QItemSelectionRange &range : ranges) {
        for (int row = range.top(); row <= range.bottom(); ++row) {
            selected << row;
        }
    }
    const QList<int> before = m_selectionOrder;
    m_selectionOrder.removeIf([&selected](int row) {
        return !selected.contains(row);
    });
    for (const int row : std::as_const(m_selectionOrder)) {
        selected.remove(row);
    }
    // Rows that were added together count from the last one before them, and end with the one the user went to.
    const int current = m_view->currentIndex().row();
    const int start = m_selectionOrder.isEmpty() ? current : m_selectionOrder.last();
    QList<int> added(selected.cbegin(), selected.cend());
    std::ranges::sort(added, {}, [start](int row) {
        return std::pair(std::abs(row - start), row);
    });
    m_selectionOrder += added;
    if (added.size() > 1 && m_selectionOrder.removeOne(current)) {
        m_selectionOrder << current;
    }
    m_selectionHasChanged = m_selectionHasChanged || m_selectionOrder != before;
}

void RevisionGrid::updateSelectedCommit()
{
    if (m_isRestoring) {
        return;
    }
    // Qt reports the current row and the selection one after the other, so for a moment they disagree.
    const QItemSelectionModel *selection = m_view->selectionModel();
    QModelIndex latest = selection->currentIndex();
    if (!selection->isRowSelected(latest.row())) {
        latest = m_selected;
        if (!latest.isValid() || !selection->isRowSelected(latest.row())) {
            latest = m_selectionOrder.isEmpty() ? QModelIndex() : m_model->index(m_selectionOrder.last(), 0);
        }
    }
    if (latest.isValid()) {
        m_wanted.clear();
        setMissingCommit({});
    }
    const bool selectionHasChanged = std::exchange(m_selectionHasChanged, false);
    if (latest.row() != m_selected.row()) {
        m_selected = latest.siblingAtColumn(0);
        Q_EMIT selectedCommitChanged();
    } else if (selectionHasChanged) {
        Q_EMIT selectionChanged();
    }
}

QPoint RevisionGrid::selectedPosition() const
{
    return m_view->viewport()->mapToGlobal(m_view->visualRect(m_selected).center());
}

void RevisionGrid::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange) {
        sizeColumns();
    }
}

void RevisionGrid::sizeColumns()
{
    // The message gets the rest.
    const int characterWidth = fontMetrics().averageCharWidth();
    QHeaderView *header = m_view->header();
    header->resizeSection(RevisionModel::BodyColumn, 7 * characterWidth);
    header->resizeSection(RevisionModel::AuthorColumn, 18 * characterWidth);
    header->resizeSection(RevisionModel::DateColumn, 18 * characterWidth);
    header->resizeSection(RevisionModel::ShaColumn, 11 * characterWidth);
}

void RevisionGrid::contextMenuEvent(QContextMenuEvent *event)
{
    const QWidget *viewport = m_view->viewport();
    QPoint position = event->globalPos();
    if (event->reason() == QContextMenuEvent::Keyboard) {
        position = selectedPosition();
    }
    const QPoint local = viewport->mapFromGlobal(position);
    if (m_selected.isValid() && viewport->rect().contains(local) && m_view->indexAt(local).isValid()) {
        Q_EMIT contextMenuRequested(position);
    }
}
