#include "features/features.h"

#include "app/commandregistry.h"
#include "windows/commitwindow.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QPointer>

#include <memory>

void addCommit(MainWindow *window)
{
    const auto commitWindow = std::make_shared<QPointer<CommitWindow>>();
    window->commands()->add({
        .id = QStringLiteral("commit.open"),
        .text = i18nc("@action", "&Commit…"),
        .icon = QStringLiteral("vcs-commit"),
        .shortcuts = {Qt::CTRL | Qt::Key_Space},
        .menu = MenuId::Commands,
        .section = 0,
        .inToolBar = true,
        .run =
            [window, commitWindow] {
                // A window that was closed is still there for a moment.
                if (!*commitWindow || (*commitWindow)->isHidden()) {
                    *commitWindow = new CommitWindow(window);
                }
                (*commitWindow)->present();
                window->refresh();
            },
        .isAvailable = [window] { return window->repository() && window->repository()->hasWorkTree(); },
    });
}
