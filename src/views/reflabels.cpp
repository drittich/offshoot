#include "views/reflabels.h"

#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QApplication>
#include <QPainter>
#include <QPainterPath>

namespace
{
constexpr int padding = 4;
constexpr int gap = 4;
// In characters.
constexpr int longestLabel = 40;
constexpr int shortestCut = 8;

QString describe(const Ref &ref)
{
    switch (ref.kind) {
    case Ref::Kind::LocalBranch:
        return ref.isCurrent ? i18nc("@info ref label", "[current branch %1]", ref.name) : i18nc("@info ref label", "[branch %1]", ref.name);
    case Ref::Kind::RemoteBranch:
        return i18nc("@info ref label", "[remote branch %1]", ref.name);
    case Ref::Kind::Tag:
        return i18nc("@info ref label", "[tag %1]", ref.name);
    case Ref::Kind::Stash:
        return i18nc("@info ref label", "[%1]", ref.name);
    }
    Q_UNREACHABLE_RETURN({});
}

/// Red for local branches, green for remote ones and blue for tags, readable on light and dark themes.
QColor labelColor(Ref::Kind kind, const QPalette &palette)
{
    const bool dark = palette.color(QPalette::Base).lightness() < 128;
    switch (kind) {
    case Ref::Kind::LocalBranch:
        return dark ? QColor(0xff, 0x8a, 0x80) : QColor(0xa0, 0x14, 0x14);
    case Ref::Kind::RemoteBranch:
        return dark ? QColor(0x81, 0xd4, 0x84) : QColor(0x0b, 0x6e, 0x1d);
    case Ref::Kind::Tag:
    case Ref::Kind::Stash:
        break;
    }
    return dark ? QColor(0x82, 0xb8, 0xff) : QColor(0x1a, 0x4f, 0xa3);
}

/// A rounded box, or for a tag the shape of a luggage tag, so that colour isn't the only difference.
QPainterPath labelShape(Ref::Kind kind, const QRectF &rect)
{
    QPainterPath path;
    if (kind == Ref::Kind::Tag) {
        const qreal point = rect.height() / 3;
        path.moveTo(rect.left(), rect.center().y());
        path.lineTo(rect.left() + point, rect.top());
        path.lineTo(rect.topRight());
        path.lineTo(rect.bottomRight());
        path.lineTo(rect.left() + point, rect.bottom());
        path.closeSubpath();
    } else {
        path.addRoundedRect(rect, 2, 2);
    }
    return path;
}

/// Paints one label at the left of @p space and returns its width, or 0 if it doesn't fit.
int paintLabel(QPainter *painter, const Ref &ref, const QRect &space, const QFont &baseFont, const QPalette &palette)
{
    QFont font = baseFont;
    font.setBold(ref.isCurrent);
    const QFontMetrics metrics(font);
    const int height = qMin(space.height() - 2, metrics.height() + 2);
    // The current branch starts with an arrow, and a tag with its point.
    const int lead = ref.isCurrent || ref.kind == Ref::Kind::Tag ? height / 2 : 0;
    const int available = space.width() - 2 * padding - lead;
    const int textWidth = metrics.horizontalAdvance(ref.name);
    if (textWidth > available && available < shortestCut * metrics.averageCharWidth()) {
        return 0;
    }
    const QString text = metrics.elidedText(ref.name, Qt::ElideRight, qMin(available, longestLabel * metrics.averageCharWidth()));
    const int width = 2 * padding + lead + metrics.horizontalAdvance(text);

    const QRect box(space.left(), space.top() + (space.height() - height) / 2, width, height);
    const QColor color = labelColor(ref.kind, palette);
    const QColor base = palette.color(QPalette::Base);
    const qreal tint = ref.isCurrent ? 0.25 : 0.08;
    const QColor fill = QColor::fromRgbF(base.redF() + (color.redF() - base.redF()) * tint,
                                         base.greenF() + (color.greenF() - base.greenF()) * tint,
                                         base.blueF() + (color.blueF() - base.blueF()) * tint);
    painter->setPen(QPen(color, 1));
    painter->setBrush(fill);
    painter->drawPath(labelShape(ref.kind, QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5)));
    if (ref.isCurrent) {
        const QRectF arrow(box.left() + padding, box.top() + height * 0.25, height * 0.3, height * 0.5);
        painter->setBrush(color);
        painter->drawPolygon(QPolygonF({arrow.topLeft(), QPointF(arrow.right(), arrow.center().y()), arrow.bottomLeft()}));
    }
    painter->setFont(font);
    painter->drawText(box.adjusted(padding + lead, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, text);
    return width;
}

/// Paints the mark of the base for comparisons at the left of @p space and returns its width. Unlike a ref's
/// label it is filled, so that it stands out.
int paintBaseMark(QPainter *painter, const QRect &space, const QFont &font, const QPalette &palette)
{
    const QString text = i18nc("@info label on the commit that others are compared with", "Base");
    const QFontMetrics metrics(font);
    const int height = qMin(space.height() - 2, metrics.height() + 2);
    const QRect box(space.left(), space.top() + (space.height() - height) / 2, metrics.horizontalAdvance(text) + 2 * padding, height);
    painter->setPen(Qt::NoPen);
    painter->setBrush(palette.color(QPalette::Text));
    painter->drawRoundedRect(box, 2, 2);
    painter->setPen(palette.color(QPalette::Base));
    painter->setFont(font);
    painter->drawText(box, Qt::AlignCenter | Qt::TextSingleLine, text);
    return box.width();
}
}

QStringList describeRefs(const QList<Ref> &refs)
{
    QStringList descriptions;
    for (const Ref &ref : refs) {
        descriptions << describe(ref);
    }
    return descriptions;
}

void RefLabelDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto refs = index.data(RevisionModel::RefsRole).value<QList<Ref>>();
    const bool isBase = index.data(RevisionModel::ComparisonBaseRole).toBool();
    if (refs.isEmpty() && !isBase) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem cell = option;
    initStyleOption(&cell, index);
    const QStyle *style = cell.widget ? cell.widget->style() : QApplication::style();
    const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &cell, cell.widget) + 1;
    QRect space = style->subElementRect(QStyle::SE_ItemViewItemText, &cell, cell.widget).adjusted(margin, 0, -margin, 0);
    const QString subject = cell.text;
    cell.text.clear();
    style->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);

    painter->save();
    painter->setClipRect(option.rect);
    painter->setRenderHint(QPainter::Antialiasing);
    // Many refs on one commit must not push its subject out of sight. The tooltip lists them all.
    QRect labels = space;
    labels.setWidth(space.width() * 2 / 3);
    if (isBase) {
        labels.setLeft(labels.left() + paintBaseMark(painter, labels, cell.font, cell.palette) + gap);
    }
    for (const Ref &ref : refs) {
        const int width = paintLabel(painter, ref, labels, cell.font, cell.palette);
        if (width == 0) {
            painter->setFont(cell.font);
            painter->setPen(cell.palette.color(cell.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text));
            const QString more = QStringLiteral("…");
            painter->drawText(QRect(labels.topLeft(), space.bottomRight()), Qt::AlignLeft | Qt::AlignVCenter, more);
            labels.setLeft(labels.left() + cell.fontMetrics.horizontalAdvance(more) + gap);
            break;
        }
        labels.setLeft(labels.left() + width + gap);
    }
    painter->restore();

    space.setLeft(labels.left());
    const auto group = !(cell.state & QStyle::State_Enabled) ? QPalette::Disabled
        : cell.state & QStyle::State_Active                  ? QPalette::Active
                                                             : QPalette::Inactive;
    cell.palette.setCurrentColorGroup(group);
    painter->save();
    painter->setFont(cell.font);
    style->drawItemText(painter,
                        space,
                        Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                        cell.palette,
                        true,
                        cell.fontMetrics.elidedText(subject, Qt::ElideRight, space.width()),
                        cell.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::Text);
    painter->restore();
}

QSize RefLabelDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // The same for every row, because the grid measures only the first.
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(qMax(size.height(), option.fontMetrics.height() + 6));
    return size;
}
