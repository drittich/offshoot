#include "views/filterbar.h"

#include "repository/pathtext.h"
#include "views/revisiongrid.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAction>
#include <QLineEdit>
#include <QLocale>
#include <QVBoxLayout>

namespace
{
/// The grid can't say how Git abbreviates a commit that isn't in it. This is Git's usual length.
constexpr int shortIdLength = 7;

QString describe(const HistoryFilter &filter)
{
    QStringList parts;
    if (!filter.message.isEmpty()) {
        parts << i18nc("part of a filter", "message contains “%1”", filter.message);
    }
    if (!filter.author.isEmpty()) {
        parts << i18nc("part of a filter", "author contains “%1”", filter.author);
    }
    if (!filter.id.isEmpty()) {
        parts << i18nc("part of a filter", "SHA starts with “%1”", filter.id);
    }
    if (!filter.path.isEmpty()) {
        parts << i18nc("part of a filter", "path “%1”", pathText(filter.path));
    }
    const auto date = [](QDate date) {
        return QLocale().toString(date, QLocale::ShortFormat);
    };
    if (filter.since.isValid()) {
        parts << i18nc("part of a filter", "from %1", date(filter.since));
    }
    if (filter.until.isValid()) {
        parts << i18nc("part of a filter", "up to %1", date(filter.until));
    }
    if (filter.branches == HistoryFilter::Branches::Current) {
        parts << i18nc("part of a filter", "current branch only");
    } else if (filter.branches == HistoryFilter::Branches::Matching) {
        parts << i18nc("part of a filter", "branches matching “%1”", filter.branchPattern);
    }
    if (!filter.showsRemoteBranches) {
        parts << i18nc("part of a filter", "remote branches hidden");
    }
    if (!filter.showsTags) {
        parts << i18nc("part of a filter", "tags hidden");
    }
    return parts.join(i18nc("separates the parts of a filter", "; "));
}
}

FilterBar::FilterBar(RevisionGrid *grid, QAction *clearFilter)
    : m_grid(grid)
    , m_quickFilter(new QLineEdit)
    , m_notice(new KMessageWidget)
{
    m_quickFilter->setObjectName(QStringLiteral("quickFilter"));
    m_quickFilter->setPlaceholderText(i18n("Filter by message"));
    m_quickFilter->setAccessibleName(i18n("Filter by message"));
    m_quickFilter->setClearButtonEnabled(true);
    connect(m_quickFilter, &QLineEdit::editingFinished, this, &FilterBar::applyQuickFilter);
    connect(m_quickFilter, &QLineEdit::returnPressed, m_grid, [this] {
        m_grid->setFocus();
    });
    connect(m_quickFilter, &QLineEdit::textChanged, this, [this](const QString &text) {
        if (text.isEmpty()) {
            applyQuickFilter(); // The clear button doesn't finish editing.
        }
    });

    m_notice->setObjectName(QStringLiteral("filterNotice"));
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setWordWrap(true);
    m_notice->setCloseButtonVisible(false);
    m_notice->addAction(clearFilter);
    m_notice->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_quickFilter);
    layout->addWidget(m_notice);

    connect(m_grid, &RevisionGrid::filterChanged, this, &FilterBar::showFilter);
    connect(m_grid, &RevisionGrid::missingCommitChanged, this, &FilterBar::showNotice);
}

void FilterBar::focusQuickFilter()
{
    m_quickFilter->setFocus(Qt::ShortcutFocusReason);
    m_quickFilter->selectAll();
}

void FilterBar::applyQuickFilter()
{
    HistoryFilter filter = m_grid->filter();
    filter.message = m_quickFilter->text().trimmed();
    m_grid->setFilter(filter);
}

void FilterBar::showFilter()
{
    m_quickFilter->setText(m_grid->filter().message);
    showNotice();
}

void FilterBar::showNotice()
{
    const HistoryFilter &filter = m_grid->filter();
    const QString missing = m_grid->missingCommit();
    if (missing.isEmpty()) {
        m_notice->setMessageType(KMessageWidget::Information);
        m_notice->setText(i18n("Not all commits are shown. Filter: %1.", describe(filter)));
    } else {
        m_notice->setMessageType(KMessageWidget::Warning);
        m_notice->setText(i18n("Commit %1 is not shown because of the filter: %2.", missing.first(shortIdLength), describe(filter)));
    }
    m_notice->setVisible(filter.isActive());
}
