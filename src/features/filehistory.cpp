#include "features/features.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "views/revisiongrid.h"
#include "windows/filehistorywindow.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QTabWidget>

#include <optional>

namespace
{
/// The file selected in the Diff tab, as a commit that has it in its history. Nothing if no commit does.
std::optional<FileRevision> selectedChangedFile(const MainWindow *window)
{
    const std::optional<FileList::Entry> selected = window->diffPanel()->fileList()->selectedFile();
    const std::optional<Comparison> comparison = window->diffPanel()->selectedComparison();
    if (!selected || !comparison) {
        return {};
    }
    const ChangedFile &file = selected->file;
    const auto &[from, to] = *comparison;
    // Uncommitted work is based on HEAD.
    const QString &head = window->head().commit;
    const FileRevision before{.commit = from.isUncommitted() ? head : from.commit, .path = file.oldPath.isEmpty() ? file.path : file.oldPath};
    if (to.isUncommitted()) {
        const bool isNew = file.status == ChangedFile::Status::Added || file.status == ChangedFile::Status::Untracked;
        const FileRevision committed = isNew ? FileRevision{.commit = head, .path = file.path} : before;
        // A file added since an earlier commit can be in HEAD.
        const bool cannotBeInHead = isNew && (from.kind != Revision::Kind::Commit || from.commit == head);
        return cannotBeInHead || committed.commit.isEmpty() ? std::nullopt : std::optional(committed);
    }
    if (file.status == ChangedFile::Status::Deleted) {
        // Unless they are parent and child, the second commit may never have had the file.
        const std::optional<Commit> after = window->revisionGrid()->findCommit(to.commit);
        if (!after || !after->parents.contains(from.commit)) {
            return before.commit.isEmpty() ? std::nullopt : std::optional(before);
        }
    }
    return FileRevision{.commit = to.commit, .path = file.path};
}

/// The file selected in the tab that is in front.
std::optional<FileRevision> selectedFile(const MainWindow *window)
{
    if (window->detailTabs()->currentWidget() != window->fileTree()) {
        return selectedChangedFile(window);
    }
    const std::optional<TreeFile> file = window->fileTree()->selectedFile();
    const std::optional<Commit> commit = window->revisionGrid()->selectedCommit();
    return file && commit ? std::optional(FileRevision{commit->id, file->path}) : std::nullopt;
}
}

void addFileHistory(MainWindow *window)
{
    const QString id = QStringLiteral("file.history");
    window->commands()->add({
        .id = id,
        .text = i18nc("@action", "File &History"),
        .icon = QStringLiteral("view-history"),
        .shortcuts = {Qt::Key_H},
        .panel = window->diffPanel()->fileList(),
        .menu = MenuId::ChangedFile,
        .section = 40,
        .run = [window] { (new FileHistoryWindow(window, *selectedFile(window)))->present(); },
        .isAvailable = [window] { return selectedFile(window).has_value(); },
    });
    window->commands()->addPanel(id, window->fileTree());
    window->commands()->addToMenu(id, MenuId::TreeFile, 40);
}
