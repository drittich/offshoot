#include "views/revisiongrid.h"

#include "views/reflabels.h"
#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QHeaderView>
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
    header->resizeSection(RevisionModel::AuthorColumn, 24 * characterWidth);
    header->resizeSection(RevisionModel::DateColumn, 22 * characterWidth);
    header->resizeSection(RevisionModel::ShaColumn, 14 * characterWidth);

    m_emptyMessage->setObjectName(QStringLiteral("emptyRepositoryMessage"));
    m_emptyMessage->setAlignment(Qt::AlignCenter);
    m_emptyMessage->setWordWrap(true);

    m_layout->addWidget(m_view);
    m_layout->addWidget(m_emptyMessage);
    setFocusProxy(m_view);
}

void RevisionGrid::clear()
{
    m_history.cancel();
    m_model->clear();
    m_model->setRefs({});
    m_layout->setCurrentWidget(m_view);
}

void RevisionGrid::setRefs(const Refs &refs)
{
    m_model->setRefs(refs.all);
}

void RevisionGrid::load(const std::shared_ptr<Repository> &repository, const Head &head)
{
    m_rowsAreOld = true;
    m_history = repository->loadHistory(
        head,
        [this](const QList<Commit> &commits) {
            if (std::exchange(m_rowsAreOld, false)) {
                m_model->clear();
            }
            m_model->append(commits);
            m_layout->setCurrentWidget(m_view);
        },
        [this](const std::expected<void, GitError> &result) {
            if (!result) {
                Q_EMIT loadFailed(result.error());
                return;
            }
            if (std::exchange(m_rowsAreOld, false)) {
                m_model->clear();
                m_layout->setCurrentWidget(m_emptyMessage);
            }
        });
}
