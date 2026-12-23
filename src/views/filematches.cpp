#include "views/filematches.h"

#include "repository/pathtext.h"
#include "views/filetreemodel.h"

#include <algorithm>

void FileMatches::search(const QList<TreeFile> &files, const QString &text)
{
    beginResetModel();
    m_files.clear();
    QList<TreeFile> inFolder;
    for (const TreeFile &file : files) {
        const QString path = QString::fromUtf8(file.path);
        const qsizetype last = path.lastIndexOf(text, -1, Qt::CaseInsensitive);
        if (last < 0) {
            continue;
        }
        (last > path.lastIndexOf(u'/') ? m_files : inFolder).append(file);
    }
    m_files += inFolder;
    endResetModel();
}

void FileMatches::clear()
{
    beginResetModel();
    m_files.clear();
    endResetModel();
}

std::optional<TreeFile> FileMatches::fileAt(const QModelIndex &index) const
{
    return index.isValid() ? std::optional(m_files[index.row()]) : std::nullopt;
}

QModelIndex FileMatches::find(const QByteArray &path) const
{
    const auto file = std::ranges::find(m_files, path, &TreeFile::path);
    return file == m_files.cend() ? QModelIndex() : index(int(file - m_files.cbegin()));
}

int FileMatches::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_files.size());
}

QVariant FileMatches::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    const TreeFile &file = m_files[index.row()];
    return FileTreeModel::fileData(file, pathText(file.path), role);
}
