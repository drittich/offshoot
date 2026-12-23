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

    /// Shows these groups. The path selected before is selected again if it is among them, or else the first file.
    void setGroups(const QList<Group> &groups);
    /// Empties the list, but remembers the selected path for the next groups.
    void clear();

    std::optional<Entry> selectedFile() const;

Q_SIGNALS:
    /// Another file, or none, is selected. Setting groups always emits this once.
    void selectedFileChanged();
    /// The user asked for the menu of the selected file.
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void filter();
    /// Selects the first visible file if none is, preferring @p preferred.
    void ensureSelection(QTreeWidgetItem *preferred);
    void updateSelection();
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
