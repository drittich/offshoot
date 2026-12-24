#include "windows/filetools.h"

#include "app/commandregistry.h"
#include "repository/pathtext.h"
#include "views/diffpanel.h"
#include "views/fileviewer.h"

#include <KLocalizedString>

#include <QAction>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPointer>
#include <QTemporaryDir>

namespace
{
QString fileName(const QByteArray &path)
{
    return QFileInfo(QFile::decodeName(path)).fileName();
}
}

FileTools::Selection::Selection(const Comparison &comparison, const ChangedFile &file)
    : stored(storedFile(file))
    , workingPath(file.isFromDisk && !file.oldPath.isEmpty() ? file.oldPath : file.path)
{
    // Git can't compare an untracked folder, which is a repository of its own.
    if (!file.path.endsWith('/')) {
        change = {comparison, file};
    }
}

FileTools::Selection::Selection(const TreeFile &file)
    : stored(storedFile(file))
    , workingPath(file.path)
{
}

FileTools::Selection::Selection(const DiffPanel *panel)
{
    const std::optional<FileList::Entry> selected = panel->fileList()->selectedFile();
    if (const std::optional<Comparison> comparison = panel->selectedComparison(); selected && comparison) {
        *this = Selection(*comparison, selected->file);
    }
}

FileTools::FileTools(QWidget *window, const Context &context)
    : QObject(window)
    , m_window(window)
    , m_context(context)
{
    addCommands();
}

QStringList FileTools::commandIds()
{
    return {QStringLiteral("file.difftool"), QStringLiteral("file.edit"), QStringLiteral("file.openTemporary"), QStringLiteral("file.saveAs")};
}

void FileTools::addPanel(QWidget *panel)
{
    for (const QString &id : commandIds()) {
        m_context.commands->addPanel(id, panel);
    }
}

void FileTools::addViewer(FileViewer *viewer)
{
    connect(viewer, &FileViewer::difftoolRequested, m_context.commands->action(QStringLiteral("file.difftool")), &QAction::trigger);
}

void FileTools::addCommands()
{
    m_context.commands->add({
        .id = QStringLiteral("file.difftool"),
        .text = i18nc("@action", "Open in &Difftool"),
        .icon = QStringLiteral("vcs-diff"),
        .shortcuts = {Qt::Key_F3},
        .panel = m_context.panel,
        .run = [this] { openDifftool(); },
        .isAvailable =
            [this] {
                const auto repository = m_context.repository();
                return repository && repository->hasWorkTree() && m_context.selected().change;
            },
    });
    m_context.commands->add({
        .id = QStringLiteral("file.edit"),
        .text = i18nc("@action", "&Edit File"),
        .icon = QStringLiteral("document-edit"),
        .shortcuts = {Qt::Key_F4},
        .panel = m_context.panel,
        .run = [this] { edit(); },
        .isAvailable =
            [this] {
                const auto repository = m_context.repository();
                return repository && !repository->workingFile(m_context.selected().workingPath).isEmpty();
            },
    });
    const auto hasStored = [this] {
        return m_context.repository() && m_context.selected().stored;
    };
    m_context.commands->add({
        .id = QStringLiteral("file.openTemporary"),
        .text = i18nc("@action", "&Open as Temporary File"),
        .icon = QStringLiteral("document-open"),
        .shortcuts = {Qt::CTRL | Qt::Key_F3},
        .panel = m_context.panel,
        .run = [this] { openTemporary(); },
        .isAvailable = hasStored,
    });
    m_context.commands->add({
        .id = QStringLiteral("file.saveAs"),
        .text = i18nc("@action", "Save &As…"),
        .icon = QStringLiteral("document-save-as"),
        .shortcuts = {},
        .panel = m_context.panel,
        .run = [this] { saveAs(); },
        .isAvailable = hasStored,
    });
}

void FileTools::openDifftool()
{
    const auto [comparison, file] = *m_context.selected().change; // A copy, because selected() returns a temporary object.
    const QString failure = i18n("The difftool could not show “%1”.", pathText(file.path));
    m_context.repository()->openDifftool(comparison, file, [self = QPointer(this), failure](const std::expected<void, GitError> &result) {
        if (self && !result) {
            self->m_context.showError(failure, result.error());
        }
    });
}

ProgramFailed FileTools::explain(const QString &name) const
{
    return [this, name](const GitError &error) {
        m_context.showError(i18n("“%1” could not be opened.", name), error);
    };
}

void FileTools::edit()
{
    const QString path = m_context.repository()->workingFile(m_context.selected().workingPath);
    if (path.isEmpty()) {
        m_context.showError(i18n("The file is no longer in the working directory."), {});
        return;
    }
    openInEditor(path, this, explain(QFileInfo(path).fileName()));
}

void FileTools::openTemporary()
{
    const StoredFile file = *m_context.selected().stored;
    const QString name = fileName(file.path);
    const QString failure = i18n("“%1” could not be opened.", name);
    // Each version gets a folder of its own, so that it can keep its name. The system clears these away: the app can't tell
    // when the program that shows the file is done with it.
    QTemporaryDir folder;
    if (!folder.isValid()) {
        m_context.showError(failure, {.command = {}, .output = folder.errorString()});
        return;
    }
    folder.setAutoRemove(false);
    const QString path = folder.filePath(name);
    save(file, path, failure, [this, path, name] {
        QFile::setPermissions(path, QFile::ReadOwner); // Changes to it would be lost.
        openWithDefaultApplication(path, this, explain(name));
    });
}

void FileTools::saveAs()
{
    const StoredFile file = *m_context.selected().stored;
    const QString name = fileName(file.path);
    auto *dialog = new QFileDialog(m_window, i18nc("@title:window", "Save File As"));
    dialog->setObjectName(QStringLiteral("saveFileDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAcceptMode(QFileDialog::AcceptSave);
    // Not the repository, where the file of the same name is the user's current version.
    dialog->setDirectory(QDir::homePath());
    dialog->selectFile(name);
    connect(dialog, &QFileDialog::fileSelected, this, [this, file, name](const QString &destination) {
        if (m_context.repository()) {
            save(file, destination, i18n("“%1” could not be saved.", name));
        }
    });
    dialog->open();
}

void FileTools::save(const StoredFile &file, const QString &destination, const QString &failure, const std::function<void()> &then)
{
    const int number = ++m_lastSave;
    m_saving[number] = m_context.repository()->saveVersion(file, destination, [this, number, failure, then](const std::expected<void, GitError> &result) {
        if (!result) {
            m_context.showError(failure, result.error());
        } else if (then) {
            then();
        }
        m_saving.erase(number);
    });
}
