#pragma once

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

/// A line from one row's centre to the centre of the row below it. Lanes count from zero.
struct GraphLine {
    int from;
    int to;
    int colour;
};

/// How a commit is connected to one of its parents.
struct GraphParent {
    enum State {
        Shown,
        /// Its row hasn't been appended yet.
        Pending,
        /// The history doesn't contain it, for example because of a filter. No line leads to it.
        Omitted,
    };

    QString id;
    State state;
    /// The parent's row, when shown.
    int row = -1;
    /// The lane of the parent's row, when shown.
    int lane = -1;
    /// The lane in the next row that the line to this parent goes to, unless omitted.
    int through = -1;
};

/// Everything needed to draw or describe one row of the graph.
struct GraphRow {
    int lane = 0;
    int colour = 0;
    /// First parent first.
    QList<GraphParent> parents;
    /// Lines arriving from the row above.
    QList<GraphLine> above;
    /// Lines leaving to the row below. Those starting in this row's lane belong to its commit, the others pass by.
    QList<GraphLine> below;

    bool hasOmittedParent() const;
    /// How many lanes the row takes up, counting empty ones between others.
    int laneCount() const;
};
Q_DECLARE_METATYPE(GraphRow)

/**
 * Arranges commits into lanes, one row at a time, for commits that come before their parents.
 *
 * A lane is held for each parent that is still to come. Commits waiting for the same parent share the
 * leftmost of their lanes, so the graph is only as wide as the number of different parents awaited.
 *
 * Rows are worked out again when asked for, from checkpoints, so memory doesn't grow with the width of
 * the graph.
 */
class GraphLayout
{
public:
    void clear();
    void append(const QString &id, const QStringList &parents);
    /// Call when no more rows will come. Parents that never appeared become omitted, which can change every row.
    void finish();

    int rowCount() const;
    GraphRow row(int row) const;

private:
    /// Commits are numbered in the order they are first mentioned, whether as a row or as a parent.
    using Number = int;

    struct Lane {
        /// The commit the lane leads to, or -1 when it is free.
        Number commit = -1;
        int colour = 0;
    };
    /// The lanes that arrive at a row.
    struct State {
        QList<Lane> lanes;
        int nextColour = 0;
    };
    struct Block {
        int first = -1;
        QList<GraphRow> rows;
    };

    Number numberOf(const QString &id);
    void layOut(int row);
    /// Moves @p state from @p row to the next one and returns the row's lane. Fills in @p result if it is given.
    int step(State &state, int row, GraphRow *result) const;
    const GraphRow &replayed(int row) const;

    QHash<QString, Number> m_numbers;
    /// These two are indexed by number.
    QList<QString> m_ids;
    QList<int> m_rows;

    /// These two are indexed by row. A row's parents end where the next row's begin.
    QList<Number> m_commits;
    QList<int> m_firstParent;
    QList<Number> m_parents;
    QList<int> m_lanes;

    bool m_finished = false;
    State m_state;
    QList<State> m_checkpoints;
    /// The blocks used last. Two are enough for a window that spans a checkpoint.
    mutable Block m_blocks[2];
    mutable int m_oldestBlock = 0;
};
