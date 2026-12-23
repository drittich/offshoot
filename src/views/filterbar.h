#pragma once

#include <QWidget>

class KMessageWidget;
class QAction;
class QLineEdit;
class RevisionGrid;

/// Sits above a revision grid: a quick filter for messages and, while commits are left out, a notice saying why.
class FilterBar : public QWidget
{
    Q_OBJECT

public:
    /// @p clearFilter becomes the notice's button.
    FilterBar(RevisionGrid *grid, QAction *clearFilter);

    /// Puts the cursor in the quick filter.
    void focusQuickFilter();

private:
    void applyQuickFilter();
    void showFilter();
    void showNotice();

    RevisionGrid *m_grid;
    QLineEdit *m_quickFilter;
    KMessageWidget *m_notice;
};
