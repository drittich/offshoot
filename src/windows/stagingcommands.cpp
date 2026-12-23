#include "windows/stagingcommands.h"

#include "app/commandregistry.h"
#include "repository/pathtext.h"
#include "views/diffpanel.h"
#include "views/filelist.h"
#include "views/fileviewer.h"
#include "views/textview.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/conflictwindow.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <algorithm>

StagingCommands::StagingCommands(const Context &context)
    : QObject(context.window)
    , m_context(context)
{
    addFileCommands();
    addLineCommands();
    const FileViewer *viewer = context.diff->viewer();
    const TextView *text = viewer->textView();
    connect(text, &TextView::cursorPositionChanged, this, &StagingCommands::updateLineSelection);
    connect(text, &TextView::selectionChanged, this, &StagingCommands::updateLineSelection);
    connect(viewer, &FileViewer::stateChanged, this, &StagingCommands::updateLineSelection);
}

QStringList StagingCommands::unstagedFileCommandIds()
{
    return {QStringLiteral("staging.stage"), QStringLiteral("staging.discard")};
}

QStringList StagingCommands::stagedFileCommandIds()
{
    return {QStringLiteral("staging.unstage")};
}

void StagingCommands::noteShownFiles(const QList<ChangedFile> &files)
{
    m_stamps = m_context.mainWindow->repository()->stampFiles(files);
}

bool StagingCommands::appliesTo(LineAction action, const Comparison &comparison) const
{
    const Comparison changes = action == LineAction::Unstage ? Comparison{.from = m_context.mainWindow->head().commit, .to = Revision::Kind::Index}
                                                             : Comparison{.from = Revision::Kind::Index, .to = Revision::Kind::WorkingDirectory};
    return comparison == changes;
}

FileList *StagingCommands::listFor(LineAction action) const
{
    return action == LineAction::Unstage ? m_context.staged : m_context.unstaged;
}

QList<ChangedFile> StagingCommands::selectedFiles(LineAction action) const
{
    if (m_context.unstaged == m_context.staged) {
        const std::optional<Comparison> shown = m_context.diff->selectedComparison();
        if (!shown || !appliesTo(action, *shown)) {
            return {};
        }
    }
    return listFor(action)->selectedFiles();
}

void StagingCommands::addFileCommands()
{
    m_context.commands->add({
        .id = QStringLiteral("staging.stage"),
        .text = i18nc("@action", "&Stage"),
        .icon = QStringLiteral("vcs-added"),
        .shortcuts = {Qt::Key_S},
        .panel = m_context.unstaged,
        .changesRepository = true,
        .run = [this] { stage(selectedFiles(LineAction::Stage)); },
        .isAvailable = [this] { return !selectedFiles(LineAction::Stage).isEmpty(); },
    });
    m_context.commands->add({
        .id = QStringLiteral("staging.unstage"),
        .text = i18nc("@action", "&Unstage"),
        .icon = QStringLiteral("vcs-removed"),
        .shortcuts = {Qt::Key_U},
        .panel = m_context.staged,
        .changesRepository = true,
        .run = [this] { unstage(selectedFiles(LineAction::Unstage)); },
        .isAvailable = [this] { return !selectedFiles(LineAction::Unstage).isEmpty(); },
    });
    m_context.commands->add({
        .id = QStringLiteral("staging.discard"),
        .text = i18nc("@action", "Disca&rd Changes…"),
        .icon = QStringLiteral("edit-undo"),
        .shortcuts = {Qt::Key_R},
        .panel = m_context.unstaged,
        .changesRepository = true,
        .run = [this] { discardFiles(selectedFiles(LineAction::Discard)); },
        .isAvailable =
            [this] {
                const QList<ChangedFile> files = selectedFiles(LineAction::Discard);
                return !files.isEmpty() && std::ranges::all_of(files, &Repository::canDiscard);
            },
    });
}

void StagingCommands::addLineCommands()
{
    const auto add = [this](const QString &id, const QString &text, const QString &icon, Qt::Key key, LineAction action, bool isHunk) {
        m_context.commands->add({
            .id = id,
            .text = text,
            .icon = icon,
            .shortcuts = {isHunk ? QKeySequence(Qt::SHIFT | key) : QKeySequence(key)},
            .panel = m_context.diff->viewer(),
            .menu = MenuId::Viewer,
            .section = isHunk ? -1 : -2, // Above the commands for reading.
            .changesRepository = true,
            .run =
                [this, action, isHunk] {
                    const TextView *view = m_context.diff->viewer()->textView();
                    changeLines(action, isHunk ? view->hunkChanges() : view->selectedChanges());
                },
            .isAvailable = [this, action, isHunk] { return (isHunk ? m_hasHunkChanges : m_hasSelectedChanges) && canChangeLines(action); },
        });
    };
    const QString stageIcon = QStringLiteral("vcs-added");
    const QString unstageIcon = QStringLiteral("vcs-removed");
    const QString discardIcon = QStringLiteral("edit-undo");
    add(QStringLiteral("staging.stageLines"), i18nc("@action", "S&tage Lines"), stageIcon, Qt::Key_S, LineAction::Stage, false);
    add(QStringLiteral("staging.unstageLines"), i18nc("@action", "&Unstage Lines"), unstageIcon, Qt::Key_U, LineAction::Unstage, false);
    add(QStringLiteral("staging.discardLines"), i18nc("@action", "Disca&rd Lines…"), discardIcon, Qt::Key_R, LineAction::Discard, false);
    add(QStringLiteral("staging.stageHunk"), i18nc("@action", "Stage Hunk"), stageIcon, Qt::Key_S, LineAction::Stage, true);
    add(QStringLiteral("staging.unstageHunk"), i18nc("@action", "Unstage Hunk"), unstageIcon, Qt::Key_U, LineAction::Unstage, true);
    add(QStringLiteral("staging.discardHunk"), i18nc("@action", "Discard Hunk…"), discardIcon, Qt::Key_R, LineAction::Discard, true);
}

bool StagingCommands::canChangeLines(LineAction action) const
{
    const std::optional<DiffPanel::ShownDiff> shown = m_context.diff->shownDiff();
    // A diff without changes in whitespace isn't the real one.
    return shown && appliesTo(action, shown->comparison) && !shown->options.ignoreWhitespace
        && ::canChangeLines(shown->comparison, shown->file, m_context.diff->viewer()->textView()->diff());
}

void StagingCommands::updateLineSelection()
{
    const TextView *view = m_context.diff->viewer()->textView();
    const bool hasSelectedChanges = !view->selectedChanges().isEmpty();
    const bool hasHunkChanges = !view->hunkChanges().isEmpty();
    if (hasSelectedChanges != m_hasSelectedChanges || hasHunkChanges != m_hasHunkChanges) {
        m_hasSelectedChanges = hasSelectedChanges;
        m_hasHunkChanges = hasHunkChanges;
        m_context.commands->updateAvailability();
    }
}

void StagingCommands::changeLines(LineAction action, const QList<int> &lines)
{
    if (lines.isEmpty() || !canChangeLines(action)) {
        return;
    }
    const DiffPanel::ShownDiff shown = *m_context.diff->shownDiff();
    const LineSelection selection{.comparison = shown.comparison, .file = shown.file, .diff = m_context.diff->viewer()->textView()->diff(), .lines = lines};
    const auto run = [this, action, selection] {
        m_context.diff->markOutdated(); // The next key press has to wait until the diff has been read again.
        listFor(action)->preferNextFile();
        const QString failure = action == LineAction::Stage ? i18n("The lines could not be staged.")
            : action == LineAction::Unstage                 ? i18n("The lines could not be unstaged.")
                                                            : i18n("The lines could not be discarded.");
        m_context.mainWindow->actions()->run(
            failure,
            [action, selection](const Repository &repository, const auto &done) {
                repository.changeLines(action, selection, done);
            },
            m_context.window);
    };
    if (action != LineAction::Discard) {
        run();
        return;
    }

    int added = 0;
    QStringList texts;
    for (const int position : lines) {
        const DiffLine &line = selection.diff.lines[position];
        added += line.kind == DiffLine::Kind::Added;
        texts << QString::fromUtf8(selection.diff.lineBytes(line)).trimmed();
    }
    const auto removed = int(lines.size()) - added;
    QStringList consequences;
    const bool isNew = shown.file.status == ChangedFile::Status::Untracked || shown.file.status == ChangedFile::Status::Added;
    if (isNew && lines.size() == selection.diff.addedLines) {
        consequences << i18n("These are all lines of a new file, so the file will be deleted.");
    } else if (added > 0) {
        consequences << i18np("%1 added line will be deleted from the file.", "%1 added lines will be deleted from the file.", added);
    }
    if (removed > 0) {
        consequences << i18np("%1 removed line will be put back.", "%1 removed lines will be put back.", removed);
    }
    consequences << i18n("This can’t be undone.");
    confirmAction(m_context.mainWindow,
                  {
                      .question = i18np("Discard %1 changed line in “%2”?", "Discard %1 changed lines in “%2”?", lines.size(), pathText(shown.file.path)),
                      .consequences = consequences.join(u' '),
                      .items = texts,
                      .button = i18nc("@action:button", "Discard"),
                      .icon = QStringLiteral("edit-undo"),
                  },
                  run,
                  m_context.window);
}

void StagingCommands::discardFiles(const QList<ChangedFile> &files)
{
    using Status = ChangedFile::Status;
    // Those that will be gone altogether come first.
    QStringList deleted;
    QStringList restored;
    for (const ChangedFile &file : files) {
        const QString name = pathText(file.path);
        switch (file.status) {
        case Status::Untracked:
        case Status::Added:
            deleted << i18nc("a file", "%1 (will be deleted)", name);
            break;
        case Status::Renamed:
            deleted << i18nc("a file and its name before", "%1 (will be deleted, and %2 put back)", name, pathText(file.oldPath));
            break;
        case Status::Deleted:
            restored << i18nc("a file", "%1 (will be put back)", name);
            break;
        default:
            restored << name;
        }
    }
    QStringList consequences;
    if (!deleted.isEmpty()) {
        consequences << i18np("%1 file that Git has no copy of will be deleted.", "%1 files that Git has no copy of will be deleted.", deleted.size());
    }
    if (!restored.isEmpty()) {
        consequences << i18np("%1 file will be as it is staged or, if it isn't, as in the last commit.",
                              "%1 files will be as they are staged or, if they aren't, as in the last commit.",
                              restored.size());
    }
    consequences << i18n("This can’t be undone.");
    confirmAction(m_context.mainWindow,
                  {
                      .question = files.size() == 1 ? i18n("Discard the unstaged changes to “%1”?", pathText(files.first().path))
                                                    : i18n("Discard the unstaged changes to %1 files?", QString::number(files.size())),
                      .consequences = consequences.join(u' '),
                      .items = deleted + restored,
                      .button = i18nc("@action:button", "Discard"),
                      .icon = QStringLiteral("edit-undo"),
                  },
                  [this, files, stamps = m_stamps] {
                      m_context.unstaged->preferNextFile();
                      m_context.mainWindow->actions()->run(
                          i18n("The changes could not be discarded."),
                          [files, stamps](const Repository &repository, const auto &done) {
                              repository.discard(files, stamps, done);
                          },
                          m_context.window);
                  },
                  m_context.window);
}

void StagingCommands::stage(const QList<ChangedFile> &files)
{
    m_context.unstaged->preferNextFile();
    if (std::ranges::contains(files, ChangedFile::Status::Conflicted, &ChangedFile::status)) {
        stageResolved(m_context.mainWindow, files, m_context.window);
        return;
    }
    m_context.mainWindow->actions()->run(
        i18n("The files could not be staged."),
        [files](const Repository &repository, const auto &done) {
            repository.stage(files, done);
        },
        m_context.window);
}

void StagingCommands::unstage(const QList<ChangedFile> &files)
{
    m_context.staged->preferNextFile();
    m_context.mainWindow->actions()->run(
        i18n("The files could not be unstaged."),
        [files](const Repository &repository, const auto &done) {
            repository.unstage(files, done);
        },
        m_context.window);
}
