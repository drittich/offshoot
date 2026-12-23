#pragma once

#include "repository/diff.h"

#include <QWidget>

#include <optional>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;

/// A list of changed files that can be filtered, in groups with a heading each.
class FileList : public QWidget
{
    Q_OBJECT

public:
    struct Group {
        QString title;
        QList<ChangedFile> files;
    };

    struct Entry {
        /// The file's group, as a position in the list passed to setGroups().
        int group = 0;
        ChangedFile file;
    };

    explicit FileList(QWidget *parent = nullptr);

    /// What to call the list for screen readers, if a window has several.
    void setListName(const QString &name);
    /// Lets the user select several files. Those that are still there stay selected when the groups are set again.
    void setMultipleSelection(bool enabled);

    /// Shows these groups. The path selected before is selected again if it is among them, or else the first file.
    void setGroups(const QList<Group> &groups);
    /// Empties the list, but remembers the selected path for the next groups.
    void clear();

    /// The selected file, or with several the one selected last.
    std::optional<Entry> selectedFile() const;
    /// All selected files, in the order shown.
    QList<ChangedFile> selectedFiles() const;
    /// The files that pass the filter.
    QList<ChangedFile> shownFiles() const;

    /// Selects the next file, or with a @p step of -1 the previous one. Does nothing at the end.
    void selectNeighbour(int step);
    /// Expects the selected files to disappear: once they have, setGroups() selects the one after them instead of the first.
    void preferNextFile();

Q_SIGNALS:
    /// Another file, or none, is selected. Setting groups always emits this once.
    void selectedFileChanged();
    /// Any file was added to or removed from the selection. Setting groups always emits this too.
    void selectionChanged();
    void contextMenuRequested(const QPoint &globalPosition);

private:
    void filter();
    /// Selects the first visible file if none is, preferring @p preferred.
    void ensureSelection(QTreeWidgetItem *preferred);
    void updateSelection();
    /// The rows of files that pass the filter, or only the selected ones.
    QList<QTreeWidgetItem *> shownItems(bool selectedOnly) const;
    std::optional<Entry> entryOf(const QTreeWidgetItem *item) const;

    QLineEdit *m_filter;
    QTreeWidget *m_tree;
    QTreeWidgetItem *m_noMatch = nullptr;
    QList<Group> m_groups;
    /// Set while the rows change, when Qt's own selection signals mean nothing yet.
    bool m_isUpdating = false;
    std::optional<Entry> m_selected;
    QByteArray m_lastPath;
    int m_lastGroup = 0;
};
