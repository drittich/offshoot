#include "views/filelist.h"

#include "views/pathtext.h"

#include <KLocalizedString>

#include <QIcon>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace
{
/// The file's position in its group. Headings and notes don't have it.
constexpr int fileRole = Qt::UserRole;

struct StatusLook {
    QIcon icon;
    QString name;
};

StatusLook lookOf(ChangedFile::Status status)
{
    switch (status) {
    case ChangedFile::Status::Added:
        return {QIcon::fromTheme(QStringLiteral("vcs-added")), i18nc("@info file status", "added")};
    case ChangedFile::Status::Modified:
        return {QIcon::fromTheme(QStringLiteral("vcs-locally-modified")), i18nc("@info file status", "modified")};
    case ChangedFile::Status::Deleted:
        return {QIcon::fromTheme(QStringLiteral("vcs-removed")), i18nc("@info file status", "deleted")};
    case ChangedFile::Status::Renamed:
        return {QIcon::fromTheme(QStringLiteral("edit-rename")), i18nc("@info file status", "renamed")};
    case ChangedFile::Status::TypeChanged:
        return {QIcon::fromTheme(QStringLiteral("vcs-locally-modified")), i18nc("@info file status", "type changed")};
    case ChangedFile::Status::Conflicted:
        return {QIcon::fromTheme(QStringLiteral("vcs-conflicting")), i18nc("@info file status", "conflicted")};
    case ChangedFile::Status::Untracked:
        return {QIcon::fromTheme(QStringLiteral("unknown")), i18nc("@info file status", "untracked")};
    }
    Q_UNREACHABLE_RETURN({});
}

QString nameOf(const ChangedFile &file)
{
    if (file.oldPath.isEmpty()) {
        return pathText(file.path);
    }
    return i18nc("@item old path → new path of a renamed file", "%1 → %2", pathText(file.oldPath), pathText(file.path));
}

/// A row that isn't a file. It can't be disabled, because that would also disable the files below it.
QTreeWidgetItem *noteItem(const QString &text)
{
    auto *item = new QTreeWidgetItem({text});
    item->setToolTip(0, text);
    item->setFlags(Qt::ItemIsEnabled);
    return item;
}

/// Leaves the selection alone when a heading is clicked, and passes over headings with the keyboard.
class Tree : public QTreeWidget
{
protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        const QModelIndex index = indexAt(event->position().toPoint());
        if (!index.isValid() || index.flags().testFlag(Qt::ItemIsSelectable)) {
            QTreeWidget::mousePressEvent(event);
        }
    }

    QModelIndex moveCursor(CursorAction action, Qt::KeyboardModifiers modifiers) override
    {
        const QModelIndex wanted = QTreeWidget::moveCursor(action, modifiers);
        const bool up = action == MoveUp || action == MovePrevious;
        for (QModelIndex index = wanted; index.isValid(); index = up ? indexAbove(index) : indexBelow(index)) {
            if (index.flags().testFlag(Qt::ItemIsSelectable)) {
                return index;
            }
        }
        return currentIndex();
    }
};
}

FileList::FileList(QWidget *parent)
    : QWidget(parent)
    , m_filter(new QLineEdit)
    , m_tree(new Tree)
{
    m_filter->setObjectName(QStringLiteral("fileFilter"));
    m_filter->setPlaceholderText(i18n("Filter files…"));
    m_filter->setAccessibleName(i18n("Filter files"));
    m_filter->setClearButtonEnabled(true);

    m_tree->setObjectName(QStringLiteral("fileList"));
    m_tree->setAccessibleName(i18n("Changed files"));
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setItemsExpandable(false);
    m_tree->setIndentation(12);
    m_tree->setUniformRowHeights(true);
    m_tree->setTextElideMode(Qt::ElideMiddle);
    m_tree->setFrameShape(QFrame::NoFrame);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_filter);
    layout->addWidget(m_tree, 1);
    setFocusProxy(m_tree);

    connect(m_filter, &QLineEdit::textChanged, this, &FileList::filter);
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, &FileList::updateSelection);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        Q_EMIT contextMenuRequested(m_tree->viewport()->mapToGlobal(position));
    });
}

void FileList::setListName(const QString &name)
{
    m_tree->setAccessibleName(name);
}

void FileList::setMultipleSelection(bool enabled)
{
    m_tree->setSelectionMode(enabled ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
}

void FileList::setGroups(const QList<Group> &groups)
{
    m_isUpdating = true;
    QList<std::pair<int, QByteArray>> selectedBefore;
    for (const QTreeWidgetItem *item : shownItems(true)) {
        const Entry entry = *entryOf(item);
        selectedBefore.append({entry.group, entry.file.path});
    }
    m_groups = groups;
    m_tree->clear();
    m_noMatch = nullptr;

    std::array<StatusLook, size_t(ChangedFile::Status::Untracked) + 1> looks;
    for (size_t i = 0; i < looks.size(); ++i) {
        looks[i] = lookOf(ChangedFile::Status(i));
    }

    QTreeWidgetItem *sameFile = nullptr;
    QList<QTreeWidgetItem *> headings;
    for (int group = 0; group < m_groups.size(); ++group) {
        QTreeWidgetItem *heading = noteItem(m_groups[group].title);
        QFont font = m_tree->font();
        font.setBold(true);
        heading->setFont(0, font);
        const QList<ChangedFile> &files = m_groups[group].files;
        QList<QTreeWidgetItem *> rows;
        for (int i = 0; i < files.size(); ++i) {
            const StatusLook &look = looks[size_t(files[i].status)];
            const QString name = nameOf(files[i]);
            const QString description = i18nc("@info file, its status", "%1, %2", name, look.name);
            auto *item = new QTreeWidgetItem({name});
            item->setIcon(0, look.icon);
            item->setToolTip(0, description);
            item->setData(0, Qt::AccessibleTextRole, description);
            item->setData(0, fileRole, i);
            rows.append(item);
            if (files[i].path == m_lastPath && (!sameFile || group == m_lastGroup)) {
                sameFile = item;
            }
        }
        if (rows.isEmpty()) {
            rows.append(noteItem(i18n("No changes")));
        }
        heading->addChildren(rows);
        headings.append(heading);
    }
    m_tree->addTopLevelItems(headings);
    m_tree->expandAll();
    if (!headings.isEmpty()) {
        m_noMatch = noteItem(i18n("No files match the filter"));
        m_tree->addTopLevelItem(m_noMatch);
    }
    filter();
    QList<QTreeWidgetItem *> stillThere;
    if (m_tree->selectionMode() == QAbstractItemView::ExtendedSelection) {
        const QList<QTreeWidgetItem *> items = shownItems(false);
        std::ranges::copy_if(items, std::back_inserter(stillThere), [&](const QTreeWidgetItem *item) {
            const Entry entry = *entryOf(item);
            return selectedBefore.contains(std::pair(entry.group, entry.file.path));
        });
    }
    ensureSelection(stillThere.isEmpty() || stillThere.contains(sameFile) ? sameFile : stillThere.first());
    for (QTreeWidgetItem *item : std::as_const(stillThere)) {
        item->setSelected(true);
    }
    m_isUpdating = false;
    m_selected.reset();
    updateSelection();
    if (!m_selected) {
        Q_EMIT selectedFileChanged();
    }
}

void FileList::clear()
{
    setGroups({});
}

std::optional<FileList::Entry> FileList::selectedFile() const
{
    return m_selected;
}

void FileList::filter()
{
    const QString wanted = m_filter->text();
    bool anyVisible = false;
    for (int group = 0; group < m_groups.size(); ++group) {
        QTreeWidgetItem *heading = m_tree->topLevelItem(group);
        bool groupVisible = wanted.isEmpty();
        for (int i = 0; i < heading->childCount(); ++i) {
            QTreeWidgetItem *item = heading->child(i);
            const bool matches = wanted.isEmpty() || (item->data(0, fileRole).isValid() && item->text(0).contains(wanted, Qt::CaseInsensitive));
            item->setHidden(!matches);
            groupVisible = groupVisible || matches;
        }
        heading->setHidden(!groupVisible);
        anyVisible = anyVisible || groupVisible;
    }
    if (m_noMatch) {
        m_noMatch->setHidden(anyVisible);
    }
    if (!m_isUpdating) {
        m_isUpdating = true;
        const QList<QTreeWidgetItem *> selected = m_tree->selectedItems();
        for (QTreeWidgetItem *item : selected) {
            item->setSelected(!item->isHidden());
        }
        if (m_tree->selectedItems().isEmpty()) {
            ensureSelection(nullptr);
        }
        m_isUpdating = false;
        updateSelection();
    }
}

QList<QTreeWidgetItem *> FileList::shownItems(bool selectedOnly) const
{
    QList<QTreeWidgetItem *> items;
    for (int group = 0; group < m_tree->topLevelItemCount(); ++group) {
        const QTreeWidgetItem *heading = m_tree->topLevelItem(group);
        for (int i = 0; i < heading->childCount(); ++i) {
            QTreeWidgetItem *item = heading->child(i);
            if (!item->isHidden() && item->data(0, fileRole).isValid() && (!selectedOnly || item->isSelected())) {
                items.append(item);
            }
        }
    }
    return items;
}

QList<ChangedFile> FileList::selectedFiles() const
{
    QList<ChangedFile> files;
    for (const QTreeWidgetItem *item : shownItems(true)) {
        files.append(entryOf(item)->file);
    }
    return files;
}

QList<ChangedFile> FileList::shownFiles() const
{
    QList<ChangedFile> files;
    for (const QTreeWidgetItem *item : shownItems(false)) {
        files.append(entryOf(item)->file);
    }
    return files;
}

void FileList::selectNeighbour(int step)
{
    const QList<QTreeWidgetItem *> items = shownItems(false);
    QTreeWidgetItem *current = m_tree->currentItem();
    const qsizetype position = items.indexOf(current && current->isSelected() ? current : m_tree->selectedItems().value(0));
    if (position >= 0 && position + step >= 0 && position + step < items.size()) {
        ensureSelection(items[position + step]);
    }
}

void FileList::preferNextFile()
{
    const QList<QTreeWidgetItem *> items = shownItems(false);
    const QTreeWidgetItem *preferred = nullptr;
    bool passedSelection = false;
    for (const QTreeWidgetItem *item : items) {
        if (item->isSelected()) {
            passedSelection = true;
        } else {
            preferred = item;
            if (passedSelection) {
                break;
            }
        }
    }
    if (preferred) {
        const Entry entry = *entryOf(preferred);
        m_lastPath = entry.file.path;
        m_lastGroup = entry.group;
    }
}

void FileList::ensureSelection(QTreeWidgetItem *preferred)
{
    QTreeWidgetItem *item = preferred && !preferred->isHidden() ? preferred : nullptr;
    for (int group = 0; !item && group < m_groups.size(); ++group) {
        const QTreeWidgetItem *heading = m_tree->topLevelItem(group);
        for (int i = 0; !item && i < heading->childCount(); ++i) {
            QTreeWidgetItem *candidate = heading->child(i);
            if (!candidate->isHidden() && candidate->data(0, fileRole).isValid()) {
                item = candidate;
            }
        }
    }
    if (item) {
        // Spelled out because Qt would otherwise consider the keys held down at this moment.
        m_tree->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
        m_tree->scrollToItem(item);
    } else {
        m_tree->clearSelection();
        m_tree->setCurrentItem(nullptr);
    }
}

void FileList::updateSelection()
{
    if (m_isUpdating) {
        return;
    }
    const QTreeWidgetItem *current = m_tree->currentItem();
    const std::optional<Entry> selected = entryOf(current && current->isSelected() ? current : m_tree->selectedItems().value(0));
    if (selected) {
        m_lastPath = selected->file.path;
        m_lastGroup = selected->group;
    }
    const bool same = selected.has_value() == m_selected.has_value()
        && (!selected || (selected->group == m_selected->group && selected->file == m_selected->file));
    m_selected = selected;
    if (!same) {
        Q_EMIT selectedFileChanged();
    }
    Q_EMIT selectionChanged();
}

std::optional<FileList::Entry> FileList::entryOf(const QTreeWidgetItem *item) const
{
    if (!item || !item->data(0, fileRole).isValid()) {
        return {};
    }
    const int group = m_tree->indexOfTopLevelItem(item->parent());
    return Entry{group, m_groups[group].files[item->data(0, fileRole).toInt()]};
}
