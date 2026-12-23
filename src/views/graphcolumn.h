#pragma once

#include <QStyledItemDelegate>

class QTreeView;

/// Draws the commit graph in a view's graph column, and keeps the column as wide as the visible rows need.
class GraphColumn : public QStyledItemDelegate
{
    Q_OBJECT

public:
    /// Takes over the graph column of @p view, which must show a RevisionModel already.
    explicit GraphColumn(QTreeView *view);

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void scheduleFit();
    void fit();

    QTreeView *m_view;
    bool m_fitScheduled = false;
};
