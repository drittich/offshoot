#include "features/push.h"
#include "features/features.h"
#include "features/pull.h"
#include "features/remotes.h"

#include "app/commandregistry.h"
#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/pushdialog.h"

#include <KLocalizedString>

#include <algorithm>
#include <memory>

namespace
{
/// What the remotes and branches are now. The left panel may still show what they were before the last change.
struct PushState {
    Remotes remotes;
    Refs refs;

    /// The current branch, or null if HEAD is detached or the branch has no commits.
    const Ref *currentBranch() const
    {
        const auto current = std::ranges::find(refs.all, true, &Ref::isCurrent);
        return current == refs.all.end() ? nullptr : &*current;
    }
};

void withPushState(MainWindow *window, const std::function<void(const PushState &)> &then)
{
    withRemotes(window, [=](const Remotes &remotes) {
        window->actions()->prepare<Refs>(
            i18n("The branches could not be read."),
            [](const Repository &repository, const auto &done) {
                return repository.loadRefs(done);
            },
            [=](const Refs &refs) {
                then({.remotes = remotes, .refs = refs});
            });
    });
}

QString describe(const PushReport &report, const QString &branch, const QString &target)
{
    QString message = report.wasUpToDate ? i18n("“%1” already has everything on “%2”.", target, branch) : i18n("“%1” was pushed to “%2”.", branch, target);
    if (report.newTags > 0) {
        message += QLatin1Char(' ') + i18np("%1 tag was pushed.", "%1 tags were pushed.", report.newTags);
    }
    return message;
}

/// Makes a rejection count as a failure, which nothing hides, and keeps it to be explained.
Repository::Callback<PushReport> failIfRejected(const std::shared_ptr<std::optional<PushRejection>> &rejection, const Repository::Callback<PushReport> &done)
{
    return [=](const std::expected<PushReport, GitError> &report) {
        if (report && report->rejection) {
            *rejection = report->rejection;
            done(std::unexpected(report->error));
        } else {
            done(report);
        }
    };
}

/// Combines the remote's commits with those on the current branch.
void pullFirst(MainWindow *window, const PushOptions &options, const QString &branch)
{
    if (window->head().branch == branch) {
        pullBranch(window, options.remote, options.branch);
    } else {
        window->showError(i18n("“%1” isn’t checked out any more, so nothing was pulled.", branch));
    }
}

/// Explains that the remote branch isn't as it was in the confirmation.
FailureAdvice adviceOnMoved(MainWindow *window, const QString &remote, const QString &target)
{
    return {
        .text = i18n("“%1” has changed and is no longer as the confirmation said, so it was left as it is. Fetch, and look at what is new there before you "
                     "decide again.",
                     target),
        .button = i18nc("@action:button", "&Fetch"),
        .icon = QStringLiteral("vcs-pull"),
        .run = [=] { fetch(window, {.remote = remote}); },
    };
}

QString describeRefusal(const PushRejection &rejection)
{
    return rejection.reason == PushRejection::Reason::Refused ? i18n("The remote refused it: %1", rejection.message)
                                                              : i18n("Git rejected it: %1", rejection.message);
}

/// Explains a rejection and says what to do about it.
FailureAdvice adviceOn(const PushRejection &rejection, MainWindow *window, const PushOptions &options, const QString &branch, const QString &target)
{
    using Reason = PushRejection::Reason;
    switch (rejection.reason) {
    case Reason::UnknownCommits:
    case Reason::MissingCommits: {
        const bool isCurrent = window->head().branch == branch;
        QStringList text;
        text << (rejection.reason == Reason::UnknownCommits ? i18n("“%1” has commits that you don’t have yet.", target)
                                                            : i18n("“%1” has commits that aren’t on “%2”.", target, branch));
        text << (isCurrent ? i18n("Pull to combine them with yours, then push again.")
                           : i18n("Check out “%1” and pull from “%2” to combine them with yours, then push again.", branch, target));
        if (rejection.reason == Reason::MissingCommits) {
            text << i18n("If you replaced those commits on purpose, for example by amending or rebasing, choose a force push in the push dialog instead.");
        }
        if (!isCurrent) {
            return {.text = text.join(QLatin1Char('\n'))};
        }
        return {
            .text = text.join(QLatin1Char('\n')),
            .button = i18nc("@action:button", "&Pull"),
            .icon = QStringLiteral("vcs-pull"),
            .run = [=] { pullFirst(window, options, branch); },
        };
    }
    case Reason::TagExists:
        return {.text = i18n("“%1” already has another tag “%2”. Others may be using it, so it isn’t replaced. Nothing was pushed. Try again without this tag.",
                             options.remote,
                             QString::fromUtf8(rejection.ref.sliced(qstrlen("refs/tags/"))))};
    case Reason::Moved:
        return adviceOnMoved(window, options.remote, target);
    case Reason::Refused:
    case Reason::Other:
        break;
    }
    return {.text = describeRefusal(rejection)};
}

/// Says so if the running change is cancelled. Call this once it has started.
void warnIfCancelled(MainWindow *window, const QString &remote)
{
    const auto warn = [window, remote, repository = window->repository()](bool, bool isCancelled) {
        if (isCancelled && window->repository() == repository) {
            window->showSuccess(i18n("The push was cancelled, but “%1” may already have received it. Fetch to find out.", remote));
        }
    };
    QObject::connect(window->actions(), &ActionRunner::finished, window, warn, Qt::SingleShotConnection);
}

/// Runs a change to the remote. @p advise explains a rejection.
void runPush(MainWindow *window,
             const QString &remote,
             const QString &failure,
             const std::function<void(const Repository &, const std::shared_ptr<Transfer> &, Repository::Callback<PushReport>)> &change,
             const std::function<void(const PushReport &)> &then,
             const std::function<FailureAdvice(const PushRejection &)> &advise)
{
    const auto rejection = std::make_shared<std::optional<PushRejection>>();
    window->actions()->runNetworkWithResult<PushReport>(
        i18n("Pushing to “%1”", remote),
        failure,
        [=](const Repository &repository, const auto &transfer, const auto &done) {
            warnIfCancelled(window, remote);
            change(repository, transfer, failIfRejected(rejection, done));
        },
        then,
        [=, repository = window->repository()] {
            FailureAdvice advice = *rejection ? advise(**rejection) : FailureAdvice{};
            if (window->repository() != repository) {
                advice.button.clear(); // It would act on the repository that is open now.
            }
            return advice;
        });
}

QString describeFailure(BeforePush before, const QString &branch, const QString &target)
{
    switch (before) {
    case BeforePush::Committed:
        return i18n("The commit was created, but “%1” could not be pushed to “%2”.", branch, target);
    case BeforePush::Amended:
        return i18n("The commit was amended, but “%1” could not be pushed to “%2”.", branch, target);
    case BeforePush::Nothing:
        break;
    }
    return i18n("“%1” could not be pushed to “%2”.", branch, target);
}

void push(MainWindow *window, const PushOptions &options, BeforePush before)
{
    const QString branch = QString::fromUtf8(options.source.sliced(qstrlen("refs/heads/")));
    const QString target = options.remote + QLatin1Char('/') + options.branch;
    runPush(
        window,
        options.remote,
        describeFailure(before, branch, target),
        [=](const Repository &repository, const auto &transfer, const auto &done) {
            repository.push(options, transfer, done);
        },
        [=](const PushReport &report) {
            window->showSuccess(describe(report, branch, target));
        },
        [=](const PushRejection &rejection) {
            return adviceOn(rejection, window, options, branch, target);
        });
}

QStringList describeCommits(const QList<Commit> &commits)
{
    QStringList items;
    for (const Commit &commit : commits) {
        items << i18nc("@item short commit hash, subject", "%1 %2", commit.shortId, commit.subject);
    }
    return items;
}

/// Asks before a push that can take commits off the remote branch, naming them. It then goes ahead only if both branches are still as named.
void confirmForcePush(MainWindow *window, PushOptions options, const Ref &branch, const Ref &target, BeforePush before)
{
    options.overwrite = PushOptions::Overwrite{.remoteCommit = target.object, .localCommit = branch.object};
    window->actions()->prepare<QList<Commit>>(
        describeFailure(before, branch.name, target.name),
        [=](const Repository &repository, const auto &done) {
            return repository.loadCommitsBetween(target.commit, branch.commit, done);
        },
        [=](const QList<Commit> &lost) {
            const QString consequences = lost.isEmpty()
                ? i18n("As of the last fetch, “%1” has no commits that “%2” lacks, so none will be lost.", target.name, branch.name)
                : i18np("%1 commit will be removed from the remote branch, because it isn’t on the local one:",
                        "%1 commits will be removed from the remote branch, because they aren’t on the local one:",
                        lost.size());
            confirmAction(window,
                          {
                              .question = i18n("Replace “%1” with “%2”?", target.name, branch.name),
                              .consequences = i18n("If the remote branch has changed since the last fetch, nothing happens.") + QLatin1Char('\n') + consequences,
                              .items = describeCommits(lost),
                              .button = i18nc("@action:button", "Force Push"),
                              .icon = QStringLiteral("vcs-push"),
                          },
                          [=] {
                              push(window, options, before);
                          });
        });
}

void openPushDialog(MainWindow *window, const PushState &state, BeforePush before = BeforePush::Nothing)
{
    const QString introduction = before == BeforePush::Committed ? i18n("The commit was created.")
        : before == BeforePush::Amended                          ? i18n("The commit was amended.")
                                                                 : QString();
    const Ref *current = state.currentBranch();
    auto *dialog = new PushDialog(state.remotes, state.refs, current ? current->name : QString(), introduction, window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        if (const std::optional<Ref> target = dialog->overwritten()) {
            confirmForcePush(window, dialog->options(), dialog->branch(), *target, before);
        } else {
            push(window, dialog->options(), before);
        }
    });
    openActionDialog(window, dialog);
}

/// Whether a push to the upstream is surely what the user means: it exists, and has the same name or is configured to be used anyway.
bool canPushWithoutAsking(const PushState &state, const Ref &branch, const PullSource &upstream)
{
    return !branch.upstream.isMissing && (upstream.branch == branch.name || state.remotes.pushesToUpstream);
}
}

void quickPush(MainWindow *window, BeforePush before)
{
    withPushState(window, [=](const PushState &state) {
        const Ref *branch = state.currentBranch();
        const std::optional<PullSource> upstream = branch ? state.remotes.upstreamOf(branch->name) : std::nullopt;
        if (upstream && canPushWithoutAsking(state, *branch, *upstream)) {
            push(window, {.source = branch->fullName, .remote = upstream->remote, .branch = upstream->branch}, before);
        } else {
            openPushDialog(window, state, before);
        }
    });
}

bool canDeleteRemoteBranch(const MainWindow *window, const Ref &branch)
{
    const Refs refs = window->refsTree()->refs();
    return branch.kind == Ref::Kind::RemoteBranch && refs.remotes.contains(refs.remoteOf(branch));
}

void deleteRemoteBranch(MainWindow *window, const Ref &branch)
{
    const Refs refs = window->refsTree()->refs();
    const QString remote = refs.remoteOf(branch);
    const QString name = refs.nameOnRemote(branch);
    const QString failure = i18n("The branch “%1” could not be deleted on “%2”.", name, remote);
    const auto run = [=] {
        runPush(
            window,
            remote,
            failure,
            [=](const Repository &repository, const auto &transfer, const auto &done) {
                repository.deleteRemoteBranch(branch, remote, transfer, done);
            },
            [=](const PushReport &report) {
                window->showSuccess(report.wasGone ? i18n("The branch “%1” had already been deleted on “%2”.", name, remote)
                                                   : i18n("The branch “%1” was deleted on “%2”.", name, remote));
            },
            [=](const PushRejection &rejection) {
                return rejection.reason == PushRejection::Reason::Moved ? adviceOnMoved(window, remote, branch.name)
                                                                        : FailureAdvice{.text = describeRefusal(rejection)};
            });
    };
    window->actions()->prepare<QList<Commit>>(
        failure,
        [=](const Repository &repository, const auto &done) {
            return repository.loadCommitsOnlyOn(branch, window->head(), done);
        },
        [=](const QList<Commit> &lost) {
            const QString consequences = lost.isEmpty()
                ? i18n("No commits will be lost.")
                : i18np("%1 commit is on no other branch or tag here, and may be lost:", "%1 commits are on no other branch or tag here, and may be lost:", lost.size());
            confirmAction(window,
                          {
                              .question = i18n("Delete the branch “%1” on the remote “%2”?", name, remote),
                              .consequences = i18n("It will be gone for everyone who uses the remote.") + QLatin1Char('\n') + consequences,
                              .items = describeCommits(lost),
                              .button = i18nc("@action:button", "Delete"),
                              .icon = QStringLiteral("edit-delete"),
                          },
                          run);
        });
}

void addPush(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const auto canPush = [window] {
        const Refs refs = window->refsTree()->refs();
        return !refs.remotes.isEmpty() && std::ranges::contains(refs.all, Ref::Kind::LocalBranch, &Ref::kind);
    };
    commands->add({
        .id = QStringLiteral("remote.push"),
        .text = i18nc("@action", "Pus&h…"),
        .icon = QStringLiteral("vcs-push"),
        .shortcuts = {Qt::CTRL | Qt::Key_Up},
        .menu = MenuId::Commands,
        .section = 10,
        .inToolBar = true,
        .changesRepository = true,
        .run =
            [window] {
                withPushState(window, [window](const PushState &state) {
                    openPushDialog(window, state);
                });
            },
        .isAvailable = canPush,
    });
    commands->add({
        .id = QStringLiteral("remote.quickPush"),
        .text = i18nc("@action", "Quick Pu&sh"),
        .icon = QStringLiteral("vcs-push"),
        .shortcuts = {Qt::CTRL | Qt::SHIFT | Qt::Key_Up},
        .menu = MenuId::Commands,
        .section = 10,
        .changesRepository = true,
        .run = [window] { quickPush(window); },
        .isAvailable = canPush,
    });
}
