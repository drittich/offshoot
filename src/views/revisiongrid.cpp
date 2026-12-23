#include "views/revisiongrid.h"

#include "views/graphcolumn.h"
#include "views/reflabels.h"
#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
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
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &, int first) {
        selectWanted(first);
    });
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
    for (int row = 0; row < m_model->uncommittedRowCount(); ++row) {
        if (m_model->revisionAt(row) == revision) {
            selectRow(row);
        }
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

void RevisionGrid::resetRows()
{
    m_model->clear();
    if (m_repository->hasWorkTree()) {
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
    m_history = m_repository->loadHistory(
        m_head,
        m_filter,
        [this](const QList<Commit> &commits) {
            if (m_filter.omitsParents()) {
                m_found += commits;
            } else {
                showRows(commits);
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
            if (m_wantedByUser && !missing.isEmpty() && m_filter.isActive()) {
                setMissingCommit(missing);
                return;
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
    std::optional<Revision> selected;
    if (first) {
        selected = selectedRevision();
        if (m_wanted.isEmpty() && !(selected && selected->isUncommitted())) {
            m_wanted = selected ? selected->commit : m_head.commit;
            m_wantedByUser = false;
        }
        resetRows();
        showMessage({}, {});
    }
    m_model->append(commits);
    if (selected && selected->isUncommitted() && m_wanted.isEmpty()) {
        selectRevision(*selected);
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
