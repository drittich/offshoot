#include "repository/repository.h"

namespace
{
using Done = Repository::Callback<MergeOutcome>;

/// The name without "refs/<kind>/", which Git's own merge message uses.
QByteArray shortName(const QByteArray &source)
{
    return source.startsWith("refs/") ? source.sliced(source.indexOf('/', qstrlen("refs/")) + 1) : source;
}

/// Finds out what a successful merge did.
void reportSuccess(const GitRunner &git, const QByteArray &source, MergeMode mode, const Done &done)
{
    if (mode == MergeMode::Squash) {
        git.runChange({"diff", "--cached", "--quiet"}, [done](const GitResult &result) {
            // Exit code 1 means that there are differences.
            if (result.ok() || result.exitCode == 1) {
                done(result.ok() ? MergeOutcome::NothingToSquash : MergeOutcome::Squashed);
            } else {
                done(std::unexpected(result.error));
            }
        });
        return;
    }
    git.runChange({"rev-parse", "HEAD", source + "^{commit}"}, [done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        const QList<QByteArray> ids = result.output.trimmed().split('\n');
        done(ids.first() == ids.last() ? MergeOutcome::FastForwarded : MergeOutcome::Merged);
    });
}

void runMerge(const GitRunner &git, const QByteArray &source, const QByteArray &name, MergeMode mode, const Done &done)
{
    // Each option that the user's configuration could set is given, so that the choice in the dialog holds.
    GitArguments arguments{"merge", "--no-edit", "--no-autostash"};
    switch (mode) {
    case MergeMode::FastForward:
        arguments << "--no-squash" << "--commit" << "--ff";
        break;
    case MergeMode::MergeCommit:
        arguments << "--no-squash" << "--commit" << "--no-ff";
        break;
    case MergeMode::Squash:
        // Git refuses to squash with --no-ff or --commit.
        arguments << "--ff" << "--no-commit" << "--squash";
        break;
    }
    arguments << "--end-of-options" << name;
    git.runChange(arguments, [git, source, mode, done](const GitResult &merge) {
        if (merge.ok()) {
            reportSuccess(git, source, mode, done);
        } else if (merge.exitCode != 1) {
            done(std::unexpected(merge.error));
        } else {
            // Conflicts, or something else such as a hook that failed.
            git.runChange({"ls-files", "-z", "--unmerged"}, [merge, done](const GitResult &result) {
                if (result.ok() && !result.output.isEmpty()) {
                    done(MergeOutcome::Conflicts);
                } else {
                    done(std::unexpected(merge.error));
                }
            });
        }
    });
}
}

void Repository::merge(const QByteArray &source, MergeMode mode, const Head &head, Callback<MergeOutcome> done) const
{
    unlessHeadChanged(head, failureOnly(done), [git = m_git, source, mode, done] {
        git.runChange({"merge-base", "--is-ancestor", source, "HEAD"}, [git, source, mode, done](const GitResult &result) {
            if (result.ok()) {
                done(MergeOutcome::AlreadyUpToDate);
                return;
            }
            if (result.exitCode != 1) {
                done(std::unexpected(result.error));
                return;
            }
            // The short name makes a better merge message, but could mean another ref, such as a tag of the same name.
            const QByteArray name = shortName(source);
            git.runChange({"rev-parse", "--symbolic-full-name", "--verify", "--quiet", "--end-of-options", name}, [=](const GitResult &result) {
                runMerge(git, source, result.output.trimmed() == source ? name : source, mode, done);
            });
        });
    });
}
