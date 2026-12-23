#include "features/features.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/filetree.h"
#include "windows/externalprogram.h"
#include "windows/filetools.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QTabWidget>

namespace
{
/// The file selected in the list that is shown.
FileTools::Selection selectedFile(const MainWindow *window)
{
    if (window->detailTabs()->currentWidget() == window->fileTree()) {
        const std::optional<TreeFile> file = window->fileTree()->selectedFile();
        return file ? FileTools::Selection(*file) : FileTools::Selection();
    }
    const auto change = window->diffPanel()->selectedChange();
    return change ? FileTools::Selection(change->first, change->second) : FileTools::Selection();
}
}

void addExternalTools(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    auto *tools = new FileTools(window,
                                {
                                    .commands = commands,
                                    .panel = window->diffPanel()->fileList(),
                                    .repository = [window] { return window->repository(); },
                                    .selected = [window] { return selectedFile(window); },
                                    .showError = [window](const QString &message, const GitError &error) { window->showError(message, error); },
                                });
    tools->addPanel(window->fileTree());
    tools->addViewer(window->diffPanel()->viewer());
    for (const QString &id : FileTools::commandIds()) {
        commands->addToMenu(id, MenuId::ChangedFile, 10);
        if (id != QLatin1String("file.difftool")) { // A tree has nothing to compare a file with.
            commands->addToMenu(id, MenuId::TreeFile, 10);
        }
    }

    commands->add({
        .id = QStringLiteral("repository.terminal"),
        .text = i18nc("@action", "Open &Terminal"),
        .icon = QStringLiteral("utilities-terminal"),
        .shortcuts = {Qt::CTRL | Qt::Key_G},
        .menu = MenuId::Tools,
        .section = 0,
        .run =
            [window] {
                openTerminal(window->repository()->root(), window, [window](const GitError &error) {
                    window->showError(i18n("The terminal could not be opened."), error);
                });
            },
        .isAvailable = [window] { return window->repository() != nullptr; },
    });
}
