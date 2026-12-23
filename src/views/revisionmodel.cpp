#include "views/revisionmodel.h"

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
    if (!index.isValid() || role != Qt::DisplayRole) {
        return {};
    }
    const Commit &commit = m_commits.at(index.row());
    switch (index.column()) {
    case MessageColumn:
        return commit.subject;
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
    case AuthorColumn:
        return i18nc("@title:column", "Author");
    case DateColumn:
        return i18nc("@title:column", "Date");
    case ShaColumn:
        return i18nc("@title:column", "SHA");
    }
    return {};
}
