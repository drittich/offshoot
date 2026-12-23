#pragma once

#include "repository/repository.h"

#include <KMainWindow>
#include <KMessageWidget>

#include <memory>

class CommandRegistry;
class MainWindow;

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

    /// Shows the window, or brings it to the front if it is already open.
    void present();

    /// Shows text in the banner above the contents until it is closed or superseded.
    void showMessage(const QString &message, KMessageWidget::MessageType type = KMessageWidget::Information);
    void showError(const QString &message, const GitError &error = {});
    void hideMessage();

protected:
    /// Sets what the window shows below the banner.
    void setContents(QWidget *contents);

private:
    MainWindow *m_mainWindow;
    std::shared_ptr<Repository> m_repository;
    CommandRegistry *m_commands;
    KMessageWidget *m_message;
};
