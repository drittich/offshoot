#include "views/filterbar.h"

#include "views/revisiongrid.h"

#include <KLocalizedString>
#include <KMessageWidget>

#include <QAction>
#include <QFile>
#include <QLineEdit>
#include <QLocale>
#include <QVBoxLayout>

namespace
{
QString describe(const HistoryFilter &filter)
{
    QStringList parts;
    if (!filter.message.isEmpty()) {
        parts << i18nc("part of a filter", "message contains “%1”", filter.message);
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
    m_notice->setVisible(filter.isActive());
    m_notice->setText(i18n("Not all commits are shown. Filter: %1.", describe(filter)));
}
