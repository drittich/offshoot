#include "views/graphcolumn.h"

#include "graph/graphlayout.h"
#include "views/revisionmodel.h"

#include <QEvent>
#include <QHeaderView>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTreeView>

#include <algorithm>
#include <array>

namespace
{
/// Chosen to stand out against light, dark and highlighted rows alike.
constexpr std::array laneColours{
    qRgb(0x3d, 0x9b, 0xe9), // blue
    qRgb(0xa3, 0x52, 0xcc), // purple
    qRgb(0xe6, 0x4a, 0x3c), // red
    qRgb(0x2f, 0xa8, 0x66), // green
    qRgb(0xe0, 0x8a, 0x1e), // orange
    qRgb(0xd6, 0x4f, 0x9b), // pink
    qRgb(0x1f, 0xa5, 0xa8), // teal
    qRgb(0x9c, 0x7a, 0x4d), // brown
};

QColor laneColour(int colour)
{
    return QColor::fromRgb(laneColours[colour % laneColours.size()]);
}

int laneWidth(const QFontMetrics &metrics)
{
    return std::max(12, metrics.height() * 4 / 5);
}
}

GraphColumn::GraphColumn(QTreeView *view)
    : QStyledItemDelegate(view)
    , m_view(view)
{
    view->setItemDelegateForColumn(RevisionModel::GraphColumn, this);
    QHeaderView *header = view->header();
    header->setMinimumSectionSize(std::min(header->minimumSectionSize(), laneWidth(view->fontMetrics())));
    header->setSectionResizeMode(RevisionModel::GraphColumn, QHeaderView::Fixed);
    header->moveSection(header->visualIndex(RevisionModel::GraphColumn), 0);

    const QAbstractItemModel *model = view->model();
    connect(model, &QAbstractItemModel::rowsInserted, this, &GraphColumn::scheduleFit);
    connect(model, &QAbstractItemModel::modelReset, this, &GraphColumn::scheduleFit);
    connect(model, &QAbstractItemModel::dataChanged, this, &GraphColumn::scheduleFit);
    connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, &GraphColumn::scheduleFit);
    view->viewport()->installEventFilter(this);
    fit();
}

bool GraphColumn::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view->viewport()) {
        if (event->type() == QEvent::Resize || event->type() == QEvent::FontChange) {
            scheduleFit();
        }
        return false;
    }
    return QStyledItemDelegate::eventFilter(watched, event);
}

void GraphColumn::scheduleFit()
{
    if (!m_fitScheduled) {
        m_fitScheduled = true;
        QMetaObject::invokeMethod(this, &GraphColumn::fit, Qt::QueuedConnection);
    }
}

void GraphColumn::fit()
{
    m_fitScheduled = false;
    int lanes = 1;
    const int height = m_view->viewport()->height();
    for (QModelIndex index = m_view->indexAt(QPoint(0, 0)); index.isValid(); index = m_view->indexBelow(index)) {
        if (m_view->visualRect(index).top() >= height) {
            break;
        }
        lanes = std::max(lanes, index.data(RevisionModel::GraphRole).value<GraphRow>().laneCount());
    }
    // However many branches there are, leave room for the messages.
    const int width = std::min((lanes + 1) * laneWidth(m_view->fontMetrics()), m_view->viewport()->width() / 3);
    m_view->header()->resizeSection(RevisionModel::GraphColumn, width);
}

void GraphColumn::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyledItemDelegate::paint(painter, option, index); // The background, selection and focus.

    const auto row = index.data(RevisionModel::GraphRole).value<GraphRow>();
    const QRectF cell = option.rect;
    // On a whole pixel, so that the halves of a line meet without a seam.
    const qreal middle = option.rect.center().y();
    const qreal spacing = laneWidth(option.fontMetrics);
    const auto centre = [&](int lane, int rowsDown) {
        return QPointF(cell.left() + spacing * (lane + 1), middle + rowsDown * cell.height());
    };
    const auto pen = [](int colour) {
        return QPen(laneColour(colour), 2, Qt::SolidLine, Qt::FlatCap);
    };

    painter->save();
    painter->setClipRect(option.rect, Qt::IntersectClip);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);

    // Each line runs between the centres of two rows, so each of the rows draws half of it.
    const auto drawLines = [&](const QList<GraphLine> &lines, int startRow) {
        for (const GraphLine &line : lines) {
            const QPointF from = centre(line.from, startRow);
            const QPointF to = centre(line.to, startRow + 1);
            const QPointF bend(0, cell.height() / 2);
            QPainterPath path(from);
            path.cubicTo(from + bend, to - bend, to);
            painter->setPen(pen(line.colour));
            painter->drawPath(path);
        }
    };
    drawLines(row.above, -1);
    drawLines(row.below, 0);

    const QPointF node = centre(row.lane, 0);
    if (row.hasOmittedParent()) {
        // History goes on, but not in the next row.
        QPen dotted = pen(row.colour);
        dotted.setDashPattern({1, 1});
        painter->setPen(dotted);
        painter->drawLine(node, node + QPointF(0, cell.height() / 2));
    }

    const qreal radius = std::min(spacing, cell.height()) * 0.3;
    // An outline keeps the dot visible when its colour is close to the selection's.
    painter->setPen(option.state & QStyle::State_Selected ? QPen(option.palette.color(QPalette::HighlightedText), 1.5) : QPen(Qt::NoPen));
    painter->setBrush(laneColour(row.colour));
    painter->drawEllipse(node, radius, radius);
    painter->restore();
}
