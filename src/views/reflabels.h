#pragma once

#include "repository/ref.h"

#include <QStyledItemDelegate>

/// Names each ref and its kind in words, such as "[current branch main]".
QString describeRefs(const QList<Ref> &refs, const QString &separator);

/// Paints a commit's refs as labels in front of its subject. It reads them from RevisionModel::RefsRole.
class RefLabelDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};
