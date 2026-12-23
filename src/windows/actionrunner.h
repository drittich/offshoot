#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QObject>
#include <QString>

#include <functional>

class MainWindow;
class QWidget;

/**
 * Runs everything that changes the repository, one change at a time.
 *
 * From the moment a change is prepared until it has finished, commands with changesRepository are
 * disabled. Afterwards the window is refreshed, whether the change succeeded or not, and a failure is
 * shown with the Git command and all its output.
 */
class ActionRunner : public QObject
{
    Q_OBJECT

public:
    /// Starts a change in the open repository and passes it the callback.
    using Change = std::function<void(const Repository &, Repository::Callback<void>)>;
    /// Starts a read in the open repository and passes it the callback.
    template<typename T>
    using Read = std::function<Request(const Repository &, Repository::Callback<T>)>;

    explicit ActionRunner(MainWindow *window);

    /// Whether a change is running. It continues even if the repository is closed.
    bool isRunning() const;

    /// Runs a change. @p failure is what to tell the user if it fails, such as "The tag could not be created."
    /// The failure appears over @p origin, the window in which the user started it, or by default over the main window.
    void run(const QString &failure, const Change &change, QWidget *origin = nullptr);

    /// Reads what is needed to ask the user about a change, then calls @p then. Opening another
    /// repository abandons it.
    template<typename T>
    void prepare(const QString &failure, const Read<T> &read, const std::function<void(const T &)> &then)
    {
        if (!canStart(failure)) {
            return;
        }
        setPreparing(true);
        m_preparing = read(*openRepository(), [this, failure, then](const std::expected<T, GitError> &result) {
            setPreparing(false);
            if (result) {
                then(*result);
            } else {
                showFailure(failure, result.error());
            }
        });
    }

Q_SIGNALS:
    void finished(bool succeeded);

private:
    std::shared_ptr<Repository> openRepository() const;
    bool canStart(const QString &failure);
    void setPreparing(bool preparing);
    void showFailure(const QString &failure, const GitError &error, QWidget *origin = nullptr);

    MainWindow *m_window;
    Request m_preparing;
    bool m_isPreparing = false;
    bool m_isRunning = false;
};
