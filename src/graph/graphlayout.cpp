#include "graph/graphlayout.h"

#include <algorithm>

namespace
{
constexpr int rowsPerCheckpoint = 256;

template<typename Lanes>
int laneTo(const Lanes &lanes, int commit)
{
    const auto lane = std::ranges::find_if(lanes, [commit](const auto &lane) {
        return lane.commit == commit;
    });
    return lane == lanes.end() ? -1 : int(lane - lanes.begin());
}
}

bool GraphRow::hasOmittedParent() const
{
    return std::ranges::any_of(parents, [](const GraphParent &parent) {
        return parent.state == GraphParent::Omitted;
    });
}

int GraphRow::laneCount() const
{
    int last = lane;
    for (const QList<GraphLine> *lines : {&above, &below}) {
        for (const GraphLine &line : *lines) {
            last = std::max({last, line.from, line.to});
        }
    }
    return last + 1;
}

void GraphLayout::clear()
{
    *this = {};
}

GraphLayout::Number GraphLayout::numberOf(const QString &id)
{
    const auto known = m_numbers.constFind(id);
    if (known != m_numbers.constEnd()) {
        return *known;
    }
    const Number number = m_ids.size();
    m_numbers.insert(id, number);
    m_ids.append(id);
    m_rows.append(-1);
    return number;
}

void GraphLayout::append(const QString &id, const QStringList &parents)
{
    const int row = rowCount();
    const Number number = numberOf(id);
    m_rows[number] = row;
    m_commits.append(number);
    m_firstParent.append(m_parents.size());
    for (const QString &parent : parents) {
        m_parents.append(numberOf(parent));
    }

    m_lanes.append(-1);
    layOut(row);
}

void GraphLayout::finish()
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    if (m_state.lanes.isEmpty()) {
        return; // Every parent turned up.
    }
    // Lanes were held for parents that never came, so lay everything out again without them.
    m_state = {};
    m_checkpoints.clear();
    for (int row = 0; row < rowCount(); ++row) {
        layOut(row);
    }
}

void GraphLayout::layOut(int row)
{
    if (row % rowsPerCheckpoint == 0) {
        m_checkpoints.append(m_state);
    }
    m_lanes[row] = step(m_state, row, nullptr);
    // Cached rows may describe this commit as pending.
    for (Block &block : m_blocks) {
        block.first = -1;
    }
}

int GraphLayout::rowCount() const
{
    return m_commits.size();
}

GraphRow GraphLayout::row(int row) const
{
    GraphRow result = replayed(row);
    if (row > 0) {
        result.above = replayed(row - 1).below;
    }
    return result;
}

const GraphRow &GraphLayout::replayed(int row) const
{
    const int checkpoint = row / rowsPerCheckpoint;
    const int first = checkpoint * rowsPerCheckpoint;
    for (const Block &block : m_blocks) {
        if (block.first == first) {
            return block.rows.at(row - first);
        }
    }

    Block &block = m_blocks[m_oldestBlock];
    m_oldestBlock = 1 - m_oldestBlock;
    block.first = first;
    block.rows.resize(std::min(rowsPerCheckpoint, rowCount() - first));
    State state = m_checkpoints.at(checkpoint);
    for (int offset = 0; offset < block.rows.size(); ++offset) {
        GraphRow &result = block.rows[offset];
        result = {};
        step(state, first + offset, &result);
    }
    return block.rows.at(row - first);
}

int GraphLayout::step(State &state, int row, GraphRow *result) const
{
    QList<Lane> &lanes = state.lanes;
    const auto takeFreeLane = [&state, &lanes](Number commit, int except) {
        int lane = 0;
        while (lane < lanes.size() && (lanes.at(lane).commit >= 0 || lane == except)) {
            ++lane;
        }
        if (lane == lanes.size()) {
            lanes.append(Lane());
        }
        lanes[lane] = {commit, state.nextColour++};
        return lane;
    };

    const Number commit = m_commits.at(row);
    int lane = laneTo(lanes, commit);
    if (lane < 0) {
        lane = takeFreeLane(commit, -1);
    }
    const int colour = lanes.at(lane).colour;
    lanes[lane].commit = -1;
    if (result) {
        result->lane = lane;
        result->colour = colour;
        for (int other = 0; other < lanes.size(); ++other) {
            if (lanes.at(other).commit >= 0) {
                result->below.append({other, other, lanes.at(other).colour});
            }
        }
    }

    // The lane left by a line that moved. A new line there would cross it.
    int vacated = -1;
    const int parentsBegin = m_firstParent.at(row);
    const int parentsEnd = row + 1 < rowCount() ? m_firstParent.at(row + 1) : m_parents.size();
    for (int index = parentsBegin; index < parentsEnd; ++index) {
        const Number parent = m_parents.at(index);
        const int parentRow = m_rows.at(parent);
        const bool pending = parentRow < 0;
        // A parent that came before its child can't be reached by a line going down either.
        const bool omitted = pending ? m_finished : parentRow <= row;

        const bool isFirst = index == parentsBegin;
        int through = -1;
        if (!omitted) {
            through = laneTo(lanes, parent);
            if (isFirst && (through < 0 || through > lane)) {
                // The first parent continues the commit's own lane. Others waiting for it move over.
                lanes[lane] = {parent, colour};
                if (through >= 0) {
                    lanes[through].commit = -1;
                    vacated = through;
                    if (result) {
                        for (GraphLine &line : result->below) {
                            line.to = line.to == through ? lane : line.to;
                        }
                    }
                }
                through = lane;
            } else if (through < 0) {
                through = takeFreeLane(parent, vacated);
            }
        }

        if (result) {
            if (!omitted) {
                result->below.append({lane, through, isFirst ? colour : lanes.at(through).colour});
            }
            result->parents.append({
                .id = m_ids.at(parent),
                .state = omitted ? GraphParent::Omitted : pending ? GraphParent::Pending : GraphParent::Shown,
                .row = omitted ? -1 : parentRow,
                .lane = omitted || pending ? -1 : m_lanes.at(parentRow),
                .through = through,
            });
        }
    }

    while (!lanes.isEmpty() && lanes.last().commit < 0) {
        lanes.removeLast();
    }
    return lane;
}
