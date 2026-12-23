#pragma once

#include <QLabel>
#include <QString>
#include <QTimer>

class QTreeView;
class RevisionModel;

/**
 * Finds commits by their subject or author as the user types in the grid.
 *
 * It shows the text typed so far in a corner of the grid. After a pause it disappears, and typing then
 * starts a new search.
 */
class QuickSearch : public QLabel
{
    Q_OBJECT

public:
    QuickSearch(QTreeView *view, const RevisionModel *model);

    /// Whether there is a search to continue.
    bool hasText() const;
    void findNext();
    void findPrevious();
    /// Forgets the search.
    void reset();

Q_SIGNALS:
    void hasTextChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    bool handleKey(const QKeyEvent &event);
    void setSearchText(const QString &text);
    /// Selects the first match from @p start on, going round at the end, and shows the result.
    void find(int start, int direction);
    void moveToCorner();

    QTreeView *m_view;
    const RevisionModel *m_model;
    QString m_text;
    QTimer m_pause;
};
