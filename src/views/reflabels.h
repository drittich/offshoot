#pragma once

#include "repository/ref.h"

#include <QStyledItemDelegate>

/// Names each ref and its kind in words, such as "[current branch main]".
QStringList describeRefs(const QList<Ref> &refs);

/// Paints a commit's refs as labels in front of its subject, after a mark if it is the base for comparisons.
/// It reads them from RevisionModel::RefsRole and ComparisonBaseRole.
class RefLabelDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};
