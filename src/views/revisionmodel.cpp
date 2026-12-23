#include "views/revisionmodel.h"

#include "views/changecounts.h"
#include "views/reflabels.h"

#include <KLocalizedString>

#include <QBrush>
#include <QFont>
#include <QGuiApplication>
#include <QLocale>
#include <QPalette>

#include <chrono>
#include <utility>

namespace
{
/// Views lay out all their rows again after each insertion, so inserting every piece of a large
/// history separately would keep them busy with that alone.
constexpr std::chrono::milliseconds insertInterval{100};

QString absoluteDate(const QDateTime &date)
{
    return QLocale().toString(date, QLocale::ShortFormat);
}

QString relativeDate(const QDateTime &date)
{
    constexpr qint64 minute = 60;
    constexpr qint64 hour = 60 * minute;
    constexpr qint64 day = 24 * hour;
    if (!date.isValid()) {
        return {}; // Uncommitted work has none.
    }
    const qint64 seconds = date.secsTo(QDateTime::currentDateTime());
    if (seconds < 0) {
        return absoluteDate(date); // The author's clock was wrong, or this one is.
    }
    if (seconds < minute) {
        return i18nc("@item:intable how long ago", "just now");
    }
    if (seconds < hour) {
        return i18ncp("@item:intable how long ago", "%1 minute ago", "%1 minutes ago", seconds / minute);
    }
    if (seconds < day) {
        return i18ncp("@item:intable how long ago", "%1 hour ago", "%1 hours ago", seconds / hour);
    }
    const qint64 days = seconds / day;
    if (days < 7) {
        return i18ncp("@item:intable how long ago", "%1 day ago", "%1 days ago", days);
    }
    if (days < 31) {
        return i18ncp("@item:intable how long ago", "%1 week ago", "%1 weeks ago", days / 7);
    }
    if (days < 365) {
        return i18ncp("@item:intable how long ago", "%1 month ago", "%1 months ago", days * 12 / 365);
    }
    return i18ncp("@item:intable how long ago", "%1 year ago", "%1 years ago", days / 365);
}

/// A tint that keeps text readable on light and dark themes.
QBrush authorHighlight()
{
    QColor colour = QGuiApplication::palette().color(QPalette::Highlight);
    colour.setAlphaF(0.15F);
    return colour;
}
}

RevisionModel::RevisionModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    m_insertTimer.setSingleShot(true);
    m_insertTimer.setInterval(insertInterval);
    connect(&m_insertTimer, &QTimer::timeout, this, &RevisionModel::insertWaiting);
}

void RevisionModel::clear()
{
    m_waiting.clear();
    m_insertTimer.stop();
    beginResetModel();
    m_commits.clear();
    m_uncommittedRows = 0;
    m_graph.clear();
    endResetModel();
}

void RevisionModel::addUncommittedRows(const QString &head)
{
    // The graph needs something to tell these apart, but nothing else sees it.
    const QString workingDirectory = QStringLiteral("working directory");
    const QString index = QStringLiteral("index");
    const auto placeholder = [](const QString &name) {
        return Commit{.id = {}, .shortId = {}, .subject = name, .author = {}, .authorDate = {}, .parents = {}};
    };
    beginInsertRows({}, 0, 1);
    m_commits = {placeholder(i18nc("@item uncommitted changes", "Working directory")), placeholder(i18nc("@item uncommitted changes", "Commit index"))};
    m_uncommittedRows = 2;
    m_graph.append(workingDirectory, {index});
    m_graph.append(index, head.isEmpty() ? QStringList() : QStringList{head});
    endInsertRows();
}

int RevisionModel::uncommittedRowCount() const
{
    return m_uncommittedRows;
}

void RevisionModel::setStatus(const std::optional<WorkingTreeStatus> &status)
{
    m_status = status;
    if (m_uncommittedRows > 0) {
        Q_EMIT dataChanged(index(0, MessageColumn), index(m_uncommittedRows - 1, MessageColumn));
    }
}

Revision RevisionModel::revisionAt(int row) const
{
    if (row < m_uncommittedRows) {
        return row == 0 ? Revision::Kind::WorkingDirectory : Revision::Kind::Index;
    }
    return m_commits.at(row).id;
}

void RevisionModel::append(const QList<Commit> &commits)
{
    m_waiting += commits;
    if (m_commits.size() == m_uncommittedRows) {
        insertWaiting(); // The first rows are wanted at once.
    } else if (!m_insertTimer.isActive()) {
        m_insertTimer.start();
    }
}

void RevisionModel::insertWaiting()
{
    m_insertTimer.stop();
    if (m_waiting.isEmpty()) {
        return;
    }
    beginInsertRows({}, m_commits.size(), m_commits.size() + m_waiting.size() - 1);
    for (const Commit &commit : std::as_const(m_waiting)) {
        m_graph.append(commit.id, commit.parents);
    }
    m_commits += std::exchange(m_waiting, {});
    endInsertRows();
}

const Commit &RevisionModel::commitAt(int row) const
{
    return m_commits.at(row);
}

void RevisionModel::finish()
{
    insertWaiting();
    m_graph.finish();
    if (!m_commits.isEmpty()) {
        Q_EMIT dataChanged(index(0, GraphColumn), index(m_commits.size() - 1, GraphColumn));
    }
}

void RevisionModel::setRefs(const QList<Ref> &refs)
{
    m_refs.clear();
    for (const Ref &ref : refs) {
        // Stashes aren't part of the history.
        if (ref.kind == Ref::Kind::Stash || ref.commit.isEmpty()) {
            continue;
        }
        QList<Ref> &onCommit = m_refs[ref.commit];
        onCommit.insert(ref.isCurrent ? 0 : onCommit.size(), ref);
    }
    changed(MessageColumn, MessageColumn);
}

void RevisionModel::setHighlightedAuthor(const QString &author)
{
    if (author != m_highlightedAuthor) {
        m_highlightedAuthor = author;
        changed(MessageColumn, GraphColumn);
    }
}

void RevisionModel::setRelativeDates(bool relative)
{
    m_relativeDates = relative;
    changed(DateColumn, DateColumn);
}

void RevisionModel::changed(Column first, Column last)
{
    if (!m_commits.isEmpty()) {
        Q_EMIT dataChanged(index(0, first), index(m_commits.size() - 1, last));
    }
}

void RevisionModel::setComparisonBase(const QString &id)
{
    const QString previous = std::exchange(m_comparisonBase, id);
    for (const QString &commit : {previous, id}) {
        if (const int row = commit.isEmpty() ? -1 : rowOf(commit); row >= 0) {
            Q_EMIT dataChanged(index(row, MessageColumn), index(row, MessageColumn));
        }
    }
}

int RevisionModel::rowOf(const QString &commit, int from) const
{
    for (qsizetype row = from; row < m_commits.size(); ++row) {
        if (m_commits.at(row).id == commit) {
            return row;
        }
    }
    return -1;
}

QList<int> RevisionModel::rowsOf(const QStringList &commits) const
{
    QHash<QString, qsizetype> positions;
    positions.reserve(commits.size());
    for (qsizetype i = 0; i < commits.size(); ++i) {
        positions.insert(commits[i], i);
    }
    QList<int> rows(commits.size(), -1);
    qsizetype missing = positions.size();
    for (int row = m_uncommittedRows; row < m_commits.size() && missing > 0; ++row) {
        if (const auto position = positions.constFind(m_commits.at(row).id); position != positions.constEnd()) {
            rows[*position] = row;
            --missing;
        }
    }
    return rows;
}

QList<Commit> RevisionModel::childrenOf(const QString &id) const
{
    QList<Commit> children;
    for (const Commit &commit : m_commits) {
        if (commit.id == id) {
            break; // Children always come before their parents.
        }
        if (commit.parents.contains(id)) {
            children << commit;
        }
    }
    return children;
}

int RevisionModel::nearestChild(int row) const
{
    const QString &id = m_commits.at(row).id;
    int child = row - 1;
    while (child >= 0 && !m_commits.at(child).parents.contains(id)) {
        --child;
    }
    return child;
}

int RevisionModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_commits.size();
}

int RevisionModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant RevisionModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    if (role == GraphRole) {
        return QVariant::fromValue(m_graph.row(index.row()));
    }
    if (role == RevisionRole) {
        return QVariant::fromValue(revisionAt(index.row()));
    }
    if (role == Qt::AccessibleDescriptionRole) {
        return describeGraph(index.row());
    }
    if (role == Qt::AccessibleTextRole && index.column() == GraphColumn) {
        return m_commits.at(index.row()).subject;
    }
    const Commit &commit = m_commits.at(index.row());
    if (role == Qt::BackgroundRole || role == Qt::FontRole) {
        if (m_highlightedAuthor.isEmpty() || commit.author != m_highlightedAuthor) {
            return {};
        }
        if (role == Qt::BackgroundRole) {
            return authorHighlight();
        }
        if (index.column() == AuthorColumn) {
            QFont font;
            font.setBold(true);
            return font;
        }
        return {};
    }
    if (role == Qt::ToolTipRole && index.column() == DateColumn) {
        return absoluteDate(commit.authorDate);
    }
    if (index.column() == BodyColumn) {
        if (role == Qt::TextAlignmentRole) {
            return Qt::AlignCenter;
        }
        if (role == Qt::ToolTipRole && commit.hasBody) {
            return i18n("This commit's message has more than a subject.");
        }
    }
    if (index.column() == MessageColumn && role != Qt::DisplayRole) {
        const QList<Ref> refs = m_refs.value(commit.id);
        const bool isBase = !commit.id.isEmpty() && commit.id == m_comparisonBase;
        if (role == ComparisonBaseRole) {
            return isBase;
        }
        if (refs.isEmpty() && !isBase) {
            return {};
        }
        QStringList labels = describeRefs(refs);
        if (isBase) {
            labels.prepend(i18nc("@info label on a commit", "[comparison base]"));
        }
        switch (role) {
        case RefsRole:
            return QVariant::fromValue(refs);
        case Qt::ToolTipRole:
            return labels.join(QLatin1Char('\n'));
        case Qt::AccessibleTextRole:
            return QString(labels.join(QLatin1Char(' ')) + QLatin1Char(' ') + commit.subject);
        }
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (index.column()) {
    case MessageColumn:
        if (index.row() < m_uncommittedRows && m_status) {
            const QString counts = changeCounts(index.row() == 0 ? m_status->unstaged : m_status->staged);
            return i18nc("@item Working directory: 2 modified, 1 added", "%1: %2", commit.subject, counts);
        }
        return commit.subject;
    case BodyColumn:
        return commit.hasBody ? QStringLiteral("…") : QString();
    case AuthorColumn:
        return commit.author;
    case DateColumn:
        return m_relativeDates ? relativeDate(commit.authorDate) : absoluteDate(commit.authorDate);
    case ShaColumn:
        return commit.shortId;
    }
    return {};
}

QVariant RevisionModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::AccessibleTextRole && section == GraphColumn) {
        return i18nc("@title:column", "Graph"); // The column is too narrow to show a heading.
    }
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }
    switch (section) {
    case MessageColumn:
        return i18nc("@title:column", "Message");
    case BodyColumn:
        return i18nc("@title:column the message has a body", "Body");
    case AuthorColumn:
        return i18nc("@title:column", "Author");
    case DateColumn:
        return i18nc("@title:column", "Date");
    case ShaColumn:
        return i18nc("@title:column", "SHA");
    }
    return {};
}

QString RevisionModel::nameInGraph(int row) const
{
    const Commit &commit = m_commits.at(row);
    return row < m_uncommittedRows ? commit.subject : commit.shortId;
}

QString RevisionModel::describeGraph(int row) const
{
    const GraphRow graph = m_graph.row(row);
    QStringList sentences{i18nc("@info:whatsthis position in the commit graph", "Lane %1.", graph.lane + 1)};
    if (graph.parents.isEmpty()) {
        sentences << i18n("No parents.");
    }
    for (const GraphParent &parent : graph.parents) {
        const QString id = parent.id.left(row < m_uncommittedRows ? 7 : m_commits.at(row).shortId.size());
        if (parent.state == GraphParent::Omitted) {
            sentences << i18n("Parent %1 is not shown.", id);
        } else if (parent.state == GraphParent::Pending) {
            sentences << i18n("Parent %1 is not loaded yet.", id);
        } else if (parent.through != parent.lane) {
            sentences << i18n("Parent %1 in lane %2, through lane %3.", nameInGraph(parent.row), parent.lane + 1, parent.through + 1);
        } else {
            sentences << i18n("Parent %1 in lane %2.", nameInGraph(parent.row), parent.lane + 1);
        }
    }
    QStringList passing;
    for (const GraphLine &line : graph.below) {
        if (line.from == graph.lane) {
            continue;
        }
        passing << (line.from == line.to ? i18nc("a line of the commit graph", "lane %1", line.from + 1)
                                         : i18nc("a line of the commit graph changing lanes", "lane %1 into lane %2", line.from + 1, line.to + 1));
    }
    if (!passing.isEmpty()) {
        sentences << i18nc("%1 is a list of lanes", "Passing: %1.", passing.join(i18nc("separates lanes in a list", ", ")));
    }
    return sentences.join(QLatin1Char(' '));
}
