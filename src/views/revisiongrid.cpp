#include "views/revisiongrid.h"

#include "views/graphcolumn.h"
#include "views/reflabels.h"
#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QStackedLayout>
#include <QTreeView>

#include <utility>

RevisionGrid::RevisionGrid(QWidget *parent)
    : QWidget(parent)
    , m_model(new RevisionModel(this))
    , m_view(new QTreeView)
    , m_emptyMessage(new QLabel(i18n("This repository has no commits yet.\nThe history will appear here after the first commit.")))
    , m_layout(new QStackedLayout(this))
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

    m_emptyMessage->setObjectName(QStringLiteral("emptyRepositoryMessage"));
    m_emptyMessage->setAlignment(Qt::AlignCenter);
    m_emptyMessage->setWordWrap(true);

    m_layout->addWidget(m_view);
    m_layout->addWidget(m_emptyMessage);
    setFocusProxy(m_view);

    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, [this](const QModelIndex &, int first) {
        selectWanted(first);
    });
}

void RevisionGrid::clear()
{
    m_history.cancel();
    m_isLoading = false;
    m_wanted.clear();
    m_model->clear();
    m_model->setRefs({});
    Q_EMIT selectedCommitChanged();
    m_layout->setCurrentWidget(m_view);
}

void RevisionGrid::setRefs(const Refs &refs)
{
    m_model->setRefs(refs.all);
}

void RevisionGrid::selectCommit(const QString &id)
{
    m_wanted = id;
    selectWanted(0);
    if (m_isLoading && !m_wanted.isEmpty()) {
        // Until it arrives, the previous selection would be misleading.
        m_view->clearSelection();
    }
    if (m_rowsAreOld) {
        // These rows are about to be replaced, and the selection with them.
        m_wanted = id;
    } else if (!m_isLoading) {
        m_wanted.clear();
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
    m_rowsAreOld = true;
    m_isLoading = true;
    m_history = repository->loadHistory(
        head,
        [this, head](const QList<Commit> &commits) {
            const bool first = std::exchange(m_rowsAreOld, false);
            if (first) {
                if (m_wanted.isEmpty()) {
                    const std::optional<Commit> selected = selectedCommit();
                    m_wanted = selected ? selected->id : head.commit;
                }
                m_model->clear();
            }
            m_model->append(commits);
            m_layout->setCurrentWidget(m_view);
            if (first && !m_selected.isValid()) {
                Q_EMIT selectedCommitChanged();
            }
        },
        [this, head](const std::expected<void, GitError> &result) {
            if (!m_rowsAreOld) {
                m_model->finish();
            }
            m_isLoading = false;
            m_wanted.clear();
            if (!result) {
                m_rowsAreOld = false;
                Q_EMIT loadFailed(result.error());
                return;
            }
            if (std::exchange(m_rowsAreOld, false)) {
                m_model->clear();
                m_layout->setCurrentWidget(m_emptyMessage);
                Q_EMIT selectedCommitChanged();
            }
            if (!m_selected.isValid()) {
                // The commit selected before is gone.
                selectCommit(head.commit);
            }
        });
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

std::optional<Commit> RevisionGrid::findCommit(const QString &id) const
{
    const int row = m_model->rowOf(id);
    return row < 0 ? std::nullopt : std::optional(m_model->commitAt(row));
}

void RevisionGrid::updateSelectedCommit()
{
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
    }
    if (latest.row() != m_selected.row()) {
        m_selected = latest.siblingAtColumn(0);
        Q_EMIT selectedCommitChanged();
    }
}

void RevisionGrid::contextMenuEvent(QContextMenuEvent *event)
{
    const QWidget *viewport = m_view->viewport();
    QPoint position = event->globalPos();
    if (event->reason() == QContextMenuEvent::Keyboard) {
        position = viewport->mapToGlobal(m_view->visualRect(m_view->currentIndex()).center());
    }
    const QPoint local = viewport->mapFromGlobal(position);
    if (m_selected.isValid() && viewport->rect().contains(local) && m_view->indexAt(local).isValid()) {
        Q_EMIT contextMenuRequested(position);
    }
}
