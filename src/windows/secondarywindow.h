#pragma once

#include "repository/repository.h"

#include <KMainWindow>
#include <KMessageWidget>

#include <memory>

class CommandRegistry;
class MainWindow;
class ViewerCommands;

/**
 * A window about the open repository beside the main window, such as the Commit window.
 *
 * It has commands of its own, whose shortcuts work only in it. It closes when another repository is
 * opened and before the main window closes, and like any window it deletes itself when it closes.
 */
class SecondaryWindow : public KMainWindow
{
    Q_OBJECT

public:
    explicit SecondaryWindow(MainWindow *mainWindow);

    MainWindow *mainWindow() const;
    /// The repository the window is about. It never changes.
    std::shared_ptr<Repository> repository() const;
    CommandRegistry *commands() const;
    /// The commands of this window's file viewers, which each viewer has to be added to.
    ViewerCommands *viewerCommands() const;

    /// Shows the window, or brings it to the front if it is already open.
    void present();

    /// Shows text in the banner above the contents until it is closed or superseded.
    void showMessage(const QString &message, KMessageWidget::MessageType type = KMessageWidget::Information);
    void showError(const QString &message, const GitError &error = {});
    void hideMessage();

    /// Selects a commit in the main window and brings that to the front.
    void showInMainWindow(const QString &commit);

protected:
    /// Sets what the window shows below the banner.
    void setContents(QWidget *contents);

private:
    MainWindow *m_mainWindow;
    std::shared_ptr<Repository> m_repository;
    CommandRegistry *m_commands;
    ViewerCommands *m_viewerCommands;
    KMessageWidget *m_message;
};
