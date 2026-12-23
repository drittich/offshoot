#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QObject>
#include <QString>

#include <functional>
#include <memory>
#include <optional>

class MainWindow;
class QWidget;
class Transfer;

/// What to add to the dialog that reports a failure.
struct FailureAdvice {
    /// Why the change failed and what to do now. Empty adds nothing.
    QString text = {};
    /// A button that does it, such as "Pull". Empty for none.
    QString button = {};
    QString icon = {};
    std::function<void()> run = {};
};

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
    /// Starts a change that uses the network, whose commands belong to the transfer.
    using NetworkChange = std::function<void(const Repository &, const std::shared_ptr<Transfer> &, Repository::Callback<void>)>;
    /// Starts a read in the open repository and passes it the callback.
    template<typename T>
    using Read = std::function<Request(const Repository &, Repository::Callback<T>)>;

    /// Called if a change fails, to explain that better than its output does.
    using Advise = std::function<FailureAdvice()>;

    explicit ActionRunner(MainWindow *window);
    ~ActionRunner() override;

    /// Whether a change is running, or one that was announced with expectNext() is about to. It continues even if the repository
    /// is closed.
    bool isRunning() const;
    /**
     * Announces that another change belongs to the running one and follows it at once if that succeeds, such as the push after a
     * commit. If the user closes the window meanwhile, it waits for both. Without this, only the first is finished.
     */
    void expectNext();

    /// Runs a change. @p failure is what to tell the user if it fails, such as "The tag could not be created."
    /// The failure appears over @p origin, the window in which the user started it, or by default over the main window.
    void run(const QString &failure, const Change &change, QWidget *origin = nullptr);

    /**
     * Runs a change that uses the network. A dialog shows its output and can cancel it, which isn't reported as a failure.
     * @p title says what is happening, such as "Fetching from “origin”".
     */
    void runNetwork(const QString &title, const QString &failure, const NetworkChange &change, const Advise &advise = {});
    /// Whether the running change can be cancelled.
    bool canCancel() const;
    void cancel();

    /**
     * Like run(), for a change that can succeed in several ways. @p then gets the result after the window has started
     * refreshing, so it can report it with MainWindow::showSuccess(). It isn't called if the change fails or another
     * repository has been opened.
     */
    template<typename T>
    void runWithResult(const QString &failure,
                       const std::function<void(const Repository &, Repository::Callback<T>)> &change,
                       const std::function<void(const T &)> &then,
                       QWidget *origin = nullptr)
    {
        if (!canStart(failure)) {
            return;
        }
        const auto keep = keepResult(then);
        const Change run = [keep, change](const Repository &repository, const Repository::Callback<void> &done) {
            change(repository, keep(done));
        };
        this->run(failure, run, origin);
    }

    /// The same for a change that uses the network. @p then isn't called if it was cancelled either.
    template<typename T>
    void runNetworkWithResult(const QString &title,
                              const QString &failure,
                              const std::function<void(const Repository &, const std::shared_ptr<Transfer> &, Repository::Callback<T>)> &change,
                              const std::function<void(const T &)> &then,
                              const Advise &advise = {})
    {
        if (!canStart(failure)) {
            return;
        }
        const auto keep = keepResult(then);
        const NetworkChange run = [keep, change](const Repository &repository, const std::shared_ptr<Transfer> &transfer, const auto &done) {
            change(repository, transfer, keep(done));
        };
        runNetwork(title, failure, run, advise);
    }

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
            if (!m_isPreparing) {
                stopExpecting();
            }
        });
    }

Q_SIGNALS:
    /// A change has ended. If it was cancelled, it neither succeeded nor failed.
    void finished(bool succeeded, bool cancelled);
    /// The change that was announced with expectNext() didn't start, because the user has to be asked or told something first.
    void nextHeldUp();

private:
    /// Calls @p then with the result of the change that starts next, once it has finished. The function returned makes the
    /// callback that takes the result.
    template<typename T>
    std::function<Repository::Callback<T>(const Repository::Callback<void> &)> keepResult(const std::function<void(const T &)> &then)
    {
        const auto value = std::make_shared<std::optional<T>>();
        connect(
            this,
            &ActionRunner::finished,
            this,
            [this, value, then, repository = openRepository()] {
                if (*value && repository == openRepository()) {
                    then(**value);
                }
            },
            Qt::SingleShotConnection);
        return [value](const Repository::Callback<void> &done) {
            return [value, done](const std::expected<T, GitError> &result) {
                if (result) {
                    *value = *result;
                    done({});
                } else {
                    done(std::unexpected(result.error()));
                }
            };
        };
    }

    std::shared_ptr<Repository> openRepository() const;
    bool canStart(const QString &failure);
    void setPreparing(bool preparing);
    /// The next change has started or won't start by itself any more.
    void stopExpecting();
    void start(const QString &failure, const Change &change, QWidget *origin, const Advise &advise);
    void showFailure(const QString &failure, const GitError &error, QWidget *origin = nullptr, const FailureAdvice &advice = {});

    MainWindow *m_window;
    Request m_preparing;
    bool m_isPreparing = false;
    bool m_isRunning = false;
    bool m_expectsNext = false;
    /// The running change, if it uses the network.
    std::shared_ptr<Transfer> m_transfer;
};
