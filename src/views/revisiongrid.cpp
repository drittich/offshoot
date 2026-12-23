#include "views/revisiongrid.h"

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

    m_emptyMessage->setObjectName(QStringLiteral("emptyRepositoryMessage"));
    m_emptyMessage->setAlignment(Qt::AlignCenter);
    m_emptyMessage->setWordWrap(true);

    m_layout->addWidget(m_view);
    m_layout->addWidget(m_emptyMessage);
    setFocusProxy(m_view);

    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &RevisionGrid::updateSelectedCommit);
    connect(m_view->selectionModel(), &QItemSelectionModel::currentChanged, this, &RevisionGrid::updateSelectedCommit);
}

void RevisionGrid::clear()
{
    m_history.cancel();
    m_wantedCommit.clear();
    m_model->clear();
    Q_EMIT selectedCommitChanged();
    m_layout->setCurrentWidget(m_view);
}

void RevisionGrid::load(const std::shared_ptr<Repository> &repository, const Head &head)
{
    m_rowsAreOld = true;
    m_history = repository->loadHistory(
        head,
        [this, head](const QList<Commit> &commits) {
            const bool first = std::exchange(m_rowsAreOld, false);
            if (first) {
                if (m_wantedCommit.isEmpty()) {
                    const std::optional<Commit> selected = selectedCommit();
                    m_wantedCommit = selected ? selected->id : head.commit;
                }
                m_model->clear();
            }
            const int firstRow = m_model->rowCount();
            m_model->append(commits);
            m_layout->setCurrentWidget(m_view);
            selectWantedCommit(firstRow);
            if (first && !m_selected.isValid()) {
                Q_EMIT selectedCommitChanged();
            }
        },
        [this, head](const std::expected<void, GitError> &result) {
            if (!result) {
                Q_EMIT loadFailed(result.error());
                return;
            }
            if (std::exchange(m_rowsAreOld, false)) {
                m_model->clear();
                m_layout->setCurrentWidget(m_emptyMessage);
                Q_EMIT selectedCommitChanged();
            }
            m_wantedCommit.clear();
            if (!m_selected.isValid()) {
                // The commit selected before is gone.
                m_wantedCommit = head.commit;
                selectWantedCommit(0);
                m_wantedCommit.clear();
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

void RevisionGrid::selectCommit(const QString &id)
{
    m_wantedCommit = id;
    selectWantedCommit(0);
}

QList<Commit> RevisionGrid::childrenOf(const QString &id) const
{
    return m_model->childrenOf(id);
}

void RevisionGrid::selectWantedCommit(int firstRow)
{
    if (m_wantedCommit.isEmpty()) {
        return;
    }
    if (const int row = m_model->rowOf(m_wantedCommit, firstRow); row >= 0) {
        // Selecting clears the wanted commit.
        const QModelIndex index = m_model->index(row, 0);
        m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        m_view->scrollTo(index);
    }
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
        m_wantedCommit.clear();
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
