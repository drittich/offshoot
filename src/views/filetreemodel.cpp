#include "views/filetreemodel.h"

#include "views/pathtext.h"

#include <KLocalizedString>

#include <QIcon>
#include <QMimeDatabase>

#include <algorithm>
#include <vector>

struct FileTreeModel::Node {
    Node *parent = nullptr;
    int row = 0;
    /// The files in it, at any depth, as a range of all files. A file's own row has just itself.
    qsizetype begin = 0;
    qsizetype end = 0;
    /// Where its name starts in the path of any of them, and how long the path is up to its end, including a folder's slash.
    qsizetype nameStart = 0;
    qsizetype pathSize = 0;
    bool isFolder = false;
    bool isFilled = false;
    std::vector<std::unique_ptr<Node>> children = {};
};

FileTreeModel::FileTreeModel(QObject *parent)
    : QAbstractItemModel(parent)
    , m_root(new Node)
{
}

FileTreeModel::~FileTreeModel() = default;

void FileTreeModel::setFiles(const QList<TreeFile> &files)
{
    beginResetModel();
    m_files = files;
    m_root.reset(new Node{.end = files.size(), .isFolder = true});
    endResetModel();
}

const QList<TreeFile> &FileTreeModel::files() const
{
    return m_files;
}

FileTreeModel::Node *FileTreeModel::nodeAt(const QModelIndex &index) const
{
    return index.isValid() ? static_cast<Node *>(index.internalPointer()) : m_root.get();
}

void FileTreeModel::fill(Node *folder) const
{
    if (folder->isFilled || !folder->isFolder) {
        return;
    }
    folder->isFilled = true;
    const auto files = m_files.cbegin();
    for (qsizetype begin = folder->begin; begin < folder->end;) {
        const QByteArray &path = m_files[begin].path;
        const qsizetype slash = path.indexOf('/', folder->pathSize);
        auto node = std::make_unique<Node>(Node{.parent = folder, .begin = begin, .nameStart = folder->pathSize});
        if (slash < 0) {
            node->end = begin + 1;
            node->pathSize = path.size();
        } else {
            const QByteArrayView prefix = QByteArrayView(path).first(slash + 1);
            const auto isInside = [prefix](const TreeFile &file) {
                return file.path.startsWith(prefix);
            };
            node->end = std::partition_point(files + begin, files + folder->end, isInside) - files;
            node->pathSize = slash + 1;
            node->isFolder = true;
        }
        begin = node->end;
        folder->children.push_back(std::move(node));
    }

    const auto nameOf = [this](const Node &node) {
        return QByteArrayView(m_files[node.begin].path).sliced(node.nameStart, node.pathSize - node.nameStart);
    };
    std::ranges::sort(folder->children, [&nameOf](const std::unique_ptr<Node> &a, const std::unique_ptr<Node> &b) {
        if (a->isFolder != b->isFolder) {
            return a->isFolder;
        }
        const int order = nameOf(*a).compare(nameOf(*b), Qt::CaseInsensitive);
        return order != 0 ? order < 0 : nameOf(*a) < nameOf(*b);
    });
    for (size_t row = 0; row < folder->children.size(); ++row) {
        folder->children[row]->row = int(row);
    }
}

std::optional<TreeFile> FileTreeModel::fileAt(const QModelIndex &index) const
{
    const Node *node = nodeAt(index);
    return !index.isValid() || node->isFolder ? std::nullopt : std::optional(m_files[node->begin]);
}

QByteArray FileTreeModel::pathAt(const QModelIndex &index) const
{
    const Node *node = nodeAt(index);
    return index.isValid() ? m_files[node->begin].path.first(node->pathSize) : QByteArray();
}

QModelIndex FileTreeModel::find(const QByteArray &path) const
{
    Node *folder = m_root.get();
    while (folder) {
        fill(folder);
        Node *next = nullptr;
        for (const std::unique_ptr<Node> &child : folder->children) {
            const QByteArrayView childPath = QByteArrayView(m_files[child->begin].path).first(child->pathSize);
            if (childPath == path) {
                return createIndex(child->row, 0, child.get());
            }
            if (child->isFolder && path.startsWith(childPath)) {
                next = child.get();
                break;
            }
        }
        folder = next;
    }
    return {};
}

QVariant FileTreeModel::fileData(const TreeFile &file, const QString &name, int role)
{
    switch (role) {
    case Qt::DisplayRole:
        return name;
    case Qt::ToolTipRole:
        return pathText(file.path);
    case Qt::AccessibleTextRole:
        return file.kind == TreeFile::Kind::SymbolicLink ? i18nc("@info file name", "%1, symbolic link", name)
            : file.kind == TreeFile::Kind::Submodule     ? i18nc("@info file name", "%1, submodule", name)
                                                         : name;
    case Qt::DecorationRole: {
        if (file.kind == TreeFile::Kind::SymbolicLink) {
            return QIcon::fromTheme(QStringLiteral("emblem-symbolic-link"));
        }
        if (file.kind == TreeFile::Kind::Submodule) {
            return QIcon::fromTheme(QStringLiteral("folder-git"), QIcon::fromTheme(QStringLiteral("folder")));
        }
        const QMimeType type = QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension);
        return QIcon::fromTheme(type.iconName(), QIcon::fromTheme(QStringLiteral("text-x-generic")));
    }
    default:
        return {};
    }
}

QModelIndex FileTreeModel::index(int row, int column, const QModelIndex &parent) const
{
    return hasIndex(row, column, parent) ? createIndex(row, column, nodeAt(parent)->children[size_t(row)].get()) : QModelIndex();
}

QModelIndex FileTreeModel::parent(const QModelIndex &child) const
{
    Node *folder = child.isValid() ? nodeAt(child)->parent : nullptr;
    return folder && folder != m_root.get() ? createIndex(folder->row, 0, folder) : QModelIndex();
}

int FileTreeModel::rowCount(const QModelIndex &parent) const
{
    Node *node = nodeAt(parent);
    fill(node);
    return int(node->children.size());
}

int FileTreeModel::columnCount(const QModelIndex &) const
{
    return 1;
}

bool FileTreeModel::hasChildren(const QModelIndex &parent) const
{
    const Node *node = nodeAt(parent);
    return node->isFolder && node->end > node->begin;
}

QVariant FileTreeModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) {
        return {};
    }
    const Node *node = nodeAt(index);
    const TreeFile &file = m_files[node->begin];
    const qsizetype size = node->pathSize - node->nameStart - (node->isFolder ? 1 : 0);
    const auto name = [&] {
        return pathText(file.path.sliced(node->nameStart, size));
    };
    if (!node->isFolder) {
        return role == Qt::DisplayRole || role == Qt::AccessibleTextRole || role == Qt::DecorationRole || role == Qt::ToolTipRole
            ? fileData(file, name(), role)
            : QVariant();
    }
    switch (role) {
    case Qt::DisplayRole:
        return name();
    case Qt::ToolTipRole:
        return pathText(file.path.first(node->pathSize - 1));
    case Qt::AccessibleTextRole:
        return i18nc("@info folder name", "%1, folder", name());
    case Qt::DecorationRole:
        return QIcon::fromTheme(QStringLiteral("folder"));
    default:
        return {};
    }
}
