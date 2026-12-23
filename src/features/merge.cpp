#include "features/merge.h"
#include "features/features.h"

#include "app/commandregistry.h"
#include "views/operationnotice.h"
#include "views/refstree.h"
#include "views/revisiongrid.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <algorithm>

namespace
{
QString describe(MergeOutcome outcome, const QString &source, const QString &branch)
{
    switch (outcome) {
    case MergeOutcome::AlreadyUpToDate:
        return i18n("“%1” already contains “%2”, so there was nothing to merge.", branch, source);
    case MergeOutcome::FastForwarded:
        return i18n("“%1” was fast-forwarded to “%2”.", branch, source);
    case MergeOutcome::Merged:
        return i18n("“%1” was merged into “%2”.", source, branch);
    case MergeOutcome::Squashed:
        return i18n("The changes of “%1” are staged. Commit them to finish.", source);
    case MergeOutcome::NothingToSquash:
        return i18n("“%1” has no changes that “%2” lacks, so nothing was staged.", source, branch);
    case MergeOutcome::Conflicts:
        break; // The notice about the unfinished operation explains it.
    }
    return {};
}

bool isMergeable(const Ref &ref)
{
    return ref.kind != Ref::Kind::Stash && !ref.isCurrent && !ref.commit.isEmpty();
}

MergeSource sourceFor(const Ref &ref)
{
    return {.revision = ref.fullName, .text = ref.name, .name = ref.name};
}

/// Opens the dialog with @p suggested at the top of the list, followed by the other branches.
void openMergeDialog(MainWindow *window, const QList<MergeSource> &suggested)
{
    QList<MergeSource> sources = suggested;
    const QList<Ref> refs = window->refsTree()->refs().all;
    for (const Ref &ref : refs) {
        const bool isListed = std::ranges::contains(suggested, ref.fullName, &MergeSource::revision);
        if (ref.kind != Ref::Kind::Tag && isMergeable(ref) && !isListed) {
            sources << sourceFor(ref);
        }
    }

    const Head head = window->head();
    auto *dialog = new MergeDialog(head.branch, sources, !suggested.isEmpty(), window);
    QObject::connect(dialog, &QDialog::accepted, window, [=] {
        merge(window, dialog->source(), dialog->mode(), head);
    });
    openActionDialog(window, dialog);
}

/// The selected commit's branches and tags, then the commit itself. Nothing if it is the current one or isn't a commit.
QList<MergeSource> selectedCommitSources(const MainWindow *window)
{
    const std::optional<Commit> commit = window->revisionGrid()->selectedCommit();
    if (!commit || commit->id == window->head().commit) {
        return {};
    }
    QList<MergeSource> sources;
    const QList<Ref> refs = window->refsTree()->refs().all;
    for (const Ref &ref : refs) {
        if (ref.commit == commit->id && isMergeable(ref)) {
            sources << sourceFor(ref);
        }
    }
    sources << MergeSource{
        .revision = commit->id.toLatin1(),
        .text = i18nc("@item short commit hash, subject", "%1 %2", commit->shortId, commit->subject),
        .name = commit->shortId,
    };
    return sources;
}

std::optional<Ref> selectedRef(const MainWindow *window)
{
    const std::optional<Ref> ref = window->refsTree()->selectedRef();
    return ref && isMergeable(*ref) && ref->commit != window->head().commit ? ref : std::nullopt;
}

/// Whether the repository is in a state to merge anything.
bool canMerge(const MainWindow *window)
{
    return window->repository() && window->repository()->hasWorkTree() && !window->head().isDetached() && !window->head().commit.isEmpty()
        && window->operationNotice()->operation().kind == Operation::Kind::None;
}
}

void merge(MainWindow *window, const MergeSource &source, MergeMode mode, const Head &head)
{
    window->actions()->runWithResult<MergeOutcome>(
        i18n("“%1” could not be merged into “%2”.", source.name, head.branch),
        [=](const Repository &repository, const auto &done) {
            repository.merge(source.revision, mode, head, done);
        },
        [=](MergeOutcome outcome) {
            if (const QString message = describe(outcome, source.name, head.branch); !message.isEmpty()) {
                window->showSuccess(message);
            }
        });
}

void addMergeCommands(MainWindow *window)
{
    CommandRegistry *commands = window->commands();
    const QString icon = QStringLiteral("vcs-merge");
    const QString contextText = i18nc("@action", "&Merge into Current Branch…");
    commands->add({
        .id = QStringLiteral("branch.merge"),
        .text = i18nc("@action", "&Merge…"),
        .icon = icon,
        .shortcuts = {Qt::CTRL | Qt::Key_M},
        .menu = MenuId::Commands,
        .section = 30,
        .changesRepository = true,
        .run = [window] { openMergeDialog(window, selectedCommitSources(window)); },
        .isAvailable = [window] { return canMerge(window); },
    });
    commands->add({
        .id = QStringLiteral("commit.merge"),
        .text = contextText,
        .icon = icon,
        .shortcuts = {},
        .menu = MenuId::Commit,
        .section = 15,
        .changesRepository = true,
        .run = [window] { openMergeDialog(window, selectedCommitSources(window)); },
        .isAvailable = [window] { return canMerge(window) && !selectedCommitSources(window).isEmpty(); },
    });
    commands->add({
        .id = QStringLiteral("ref.merge"),
        .text = contextText,
        .icon = icon,
        .shortcuts = {},
        .menu = MenuId::Ref,
        .section = 15,
        .changesRepository = true,
        .run = [window] { openMergeDialog(window, {sourceFor(*selectedRef(window))}); },
        .isAvailable = [window] { return canMerge(window) && selectedRef(window); },
    });
}
