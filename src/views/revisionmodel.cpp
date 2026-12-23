#include "views/revisionmodel.h"

#include "views/reflabels.h"

#include <KLocalizedString>

#include <QLocale>

void RevisionModel::clear()
{
    beginResetModel();
    m_commits.clear();
    endResetModel();
}

void RevisionModel::append(const QList<Commit> &commits)
{
    if (commits.isEmpty()) {
        return;
    }
    beginInsertRows({}, m_commits.size(), m_commits.size() + commits.size() - 1);
    m_commits += commits;
    endInsertRows();
}

const Commit &RevisionModel::commitAt(int row) const
{
    return m_commits.at(row);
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
    if (!m_commits.isEmpty()) {
        Q_EMIT dataChanged(index(0, MessageColumn), index(m_commits.size() - 1, MessageColumn));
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
    const Commit &commit = m_commits.at(index.row());
    if (index.column() == BodyColumn) {
        if (role == Qt::TextAlignmentRole) {
            return Qt::AlignCenter;
        }
        if (role == Qt::ToolTipRole && commit.hasBody) {
            return i18n("This commit's message has more than a subject.");
        }
    }
    if (index.column() == MessageColumn && role != Qt::DisplayRole) {
        const auto refs = m_refs.constFind(commit.id);
        if (refs == m_refs.constEnd()) {
            return {};
        }
        switch (role) {
        case RefsRole:
            return QVariant::fromValue(*refs);
        case Qt::ToolTipRole:
            return describeRefs(*refs, QStringLiteral("\n"));
        case Qt::AccessibleTextRole:
            return QString(describeRefs(*refs, QStringLiteral(" ")) + QLatin1Char(' ') + commit.subject);
        }
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    switch (index.column()) {
    case MessageColumn:
        return commit.subject;
    case BodyColumn:
        return commit.hasBody ? QStringLiteral("…") : QString();
    case AuthorColumn:
        return commit.author;
    case DateColumn:
        return QLocale().toString(commit.authorDate, QLocale::ShortFormat);
    case ShaColumn:
        return commit.shortId;
    }
    return {};
}

QVariant RevisionModel::headerData(int section, Qt::Orientation orientation, int role) const
{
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
