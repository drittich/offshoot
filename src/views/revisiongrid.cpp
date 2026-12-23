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
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>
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
    const int characterWidth = fontMetrics().averageCharWidth();
    header->resizeSection(RevisionModel::BodyColumn, 8 * characterWidth);
    header->resizeSection(RevisionModel::AuthorColumn, 24 * characterWidth);
    header->resizeSection(RevisionModel::DateColumn, 22 * characterWidth);
    header->resizeSection(RevisionModel::ShaColumn, 14 * characterWidth);
    new GraphColumn(m_view);

    m_emptyMessage->setAlignment(Qt::AlignCenter);
    m_emptyMessage->setWordWrap(true);

    m_emptyMessage->hide();
    (new QVBoxLayout(m_view->viewport()))->addWidget(m_emptyMessage);

    m_layout->setContentsMargins({});
    m_layout->setSpacing(0);
    m_layout->addWidget(m_view, 1);
    setFocusProxy(m_view);

    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, &RevisionGrid::updateSelectedCommit);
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
        const QModelIndexList rows = m_view->selectionModel()->selectedRows();
        for (const QModelIndex &index : rows) {
            if (index.row() != m_selected.row()) {
                place.selected << m_model->commitAt(index.row()).id;
            }
        }
        place.selected << m_model->commitAt(m_selected.row()).id;
        place.selectionIsVisible = isInView(m_selected);
    }
    if (m_view->verticalScrollBar()->value() > 0) {
        for (QModelIndex index = m_view->indexAt(QPoint(0, 0)); isInView(index); index = m_view->indexBelow(index)) {
            place.visible << m_model->commitAt(index.row()).id;
        }
    }
    return place;
}

bool RevisionGrid::isInView(const QModelIndex &index) const
{
    return index.isValid() && m_view->viewport()->rect().intersects(m_view->visualRect(index));
}

bool RevisionGrid::placeHasArrived() const
{
    const Place place = currentPlace();
    const auto hasArrived = [this](const QString &id) {
        return m_foundRows.contains(id);
    };
    if (!std::ranges::all_of(place.selected, hasArrived)) {
        return false;
    }
    if (place.visible.isEmpty()) {
        return true;
    }
    // With a page below it, the first commit in view can be scrolled to where it was.
    const auto top = m_foundRows.constFind(place.visible.first());
    return top != m_foundRows.constEnd() && *top + place.visible.size() <= m_found.size();
}

void RevisionGrid::restoreSelection(const QStringList &ids)
{
    QItemSelectionModel *selection = m_view->selectionModel();
    {
        // Otherwise each step would be reported as another commit being selected.
        const QScopedValueRollback restoring(m_isRestoring, true);
        for (const QString &id : ids) {
            if (const int row = m_model->rowOf(id); row >= 0) {
                selection->setCurrentIndex(m_model->index(row, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
        }
    }
    updateSelectedCommit();
}

void RevisionGrid::restoreScrolling(const Place &place)
{
    for (qsizetype distance = 0; distance < place.visible.size(); ++distance) {
        if (const int row = m_model->rowOf(place.visible[distance]); row >= 0) {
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
        } else if (m_wanted.isEmpty() && m_selected.isValid()) {
            m_wanted = selectedCommit()->id;
            m_wantedByUser = false;
        }
        setMissingCommit({});
        // The old rows would seem to be what the new filter found.
        m_model->clear();
        Q_EMIT selectedCommitChanged();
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
        const QModelIndex index = m_model->index(row, 0);
        m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        m_view->scrollTo(index);
    }
}

void RevisionGrid::load(const std::shared_ptr<Repository> &repository, const Head &head)
{
    m_repository = repository;
    m_head = head;
    startLoading();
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
            const bool isRefresh = m_model->rowCount() > 0;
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
                m_model->clear();
                if (m_filter.isActive()) {
                    showMessage(QStringLiteral("noMatchesMessage"), i18n("No commits match the filter."));
                } else {
                    showMessage(QStringLiteral("emptyRepositoryMessage"),
                                i18n("This repository has no commits yet.\nThe history will appear here after the first commit."));
                }
                Q_EMIT selectedCommitChanged();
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
            if (!std::exchange(m_wanted, {}).isEmpty() && m_model->rowCount() > 0) {
                m_wanted = m_model->commitAt(0).id; // The filter leaves out HEAD too.
                selectWanted(0);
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
        m_model->clear();
        showMessage({}, {});
    }
    m_model->append(commits);
    if (first && !place.selected.isEmpty()) {
        restoreSelection(place.selected);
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

std::optional<Commit> RevisionGrid::selectedCommit() const
{
    if (!m_selected.isValid()) {
        return {};
    }
    return m_model->commitAt(m_selected.row());
}

QList<Commit> RevisionGrid::childrenOf(const QString &id) const
{
    return m_model->childrenOf(id);
}

std::optional<Commit> RevisionGrid::nearestChild() const
{
    const int row = m_selected.isValid() ? m_model->nearestChild(m_selected.row()) : -1;
    return row < 0 ? std::nullopt : std::optional(m_model->commitAt(row));
}

QuickSearch *RevisionGrid::quickSearch() const
{
    return m_quickSearch;
}

bool RevisionGrid::mayShow(const QString &id) const
{
    return m_isLoading || m_filter.isActive() || m_model->rowOf(id) >= 0;
}

std::optional<Commit> RevisionGrid::findCommit(const QString &id) const
{
    const int row = m_model->rowOf(id);
    return row < 0 ? std::nullopt : std::optional(m_model->commitAt(row));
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
            const QModelIndexList rows = selection->selectedRows();
            latest = rows.isEmpty() ? QModelIndex() : rows.last();
        }
    }
    if (latest.isValid()) {
        m_wanted.clear();
        setMissingCommit({});
    }
    if (latest.row() != m_selected.row()) {
        m_selected = latest.siblingAtColumn(0);
        Q_EMIT selectedCommitChanged();
    }
}

QPoint RevisionGrid::selectedPosition() const
{
    return m_view->viewport()->mapToGlobal(m_view->visualRect(m_selected).center());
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
