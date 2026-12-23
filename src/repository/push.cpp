#include "repository/push.h"
#include "git/transfer.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <algorithm>

namespace
{
/// One line of "git push --porcelain".
struct PushedRef {
    /// ' ' for a fast-forward, '+' forced, '-' deleted, '*' new, '=' up to date or '!' rejected.
    char flag;
    /// The full name on the remote.
    QByteArray target;
    /// Such as "[rejected] (fetch first)".
    QByteArray summary;
};

/// Finds the lines about refs among everything else that Git, hooks and the server print: a flag, "from:to" and a summary, separated by tabs.
QList<PushedRef> parsePushedRefs(const QByteArray &output)
{
    QList<PushedRef> refs;
    const QList<QByteArray> lines = output.split('\n');
    for (const QByteArray &line : lines) {
        const QList<QByteArray> fields = line.sliced(line.lastIndexOf('\r') + 1).split('\t');
        if (fields.size() < 3 || fields[0].size() != 1 || !QByteArrayView(" +-*=!").contains(fields[0][0])) {
            continue;
        }
        // Names of refs can't contain a colon.
        if (const qsizetype colon = fields[1].indexOf(':'); colon >= 0) {
            refs << PushedRef{.flag = fields[0][0], .target = fields[1].sliced(colon + 1), .summary = fields[2]};
        }
    }
    return refs;
}

PushRejection rejectionOf(const PushedRef &ref)
{
    using Reason = PushRejection::Reason;
    // The text in brackets may itself contain some.
    const qsizetype start = ref.summary.indexOf('(');
    const qsizetype end = ref.summary.lastIndexOf(')');
    const QByteArray message = start >= 0 && end > start ? ref.summary.sliced(start + 1, end - start - 1) : ref.summary;
    const Reason reason = ref.summary.startsWith("[remote ") ? Reason::Refused
        : message == "fetch first"                          ? Reason::UnknownCommits
        : message == "non-fast-forward"                     ? Reason::MissingCommits
        : message == "stale info"                           ? Reason::Moved
        : message == "already exists"                       ? Reason::TagExists
                                                            : Reason::Other;
    return {.reason = reason, .ref = ref.target, .message = QString::fromUtf8(message)};
}

/// The rejection to explain. With --atomic, one makes Git reject all the others too.
std::optional<PushRejection> firstRejection(const QList<PushedRef> &refs)
{
    std::optional<PushRejection> collateral;
    for (const PushedRef &ref : refs) {
        if (ref.flag != '!') {
            continue;
        }
        const PushRejection rejection = rejectionOf(ref);
        if (rejection.message != QLatin1String("atomic push failed")) {
            return rejection;
        }
        collateral = rejection;
    }
    return collateral;
}

/// The start of every push, which must do no more than it was asked, whatever the user has configured.
GitArguments pushCommand(const QString &remote)
{
    GitArguments arguments;
    // Git can't take a setting whose name contains "=" this way. It refuses to push such a branch to a mirror.
    if (!remote.contains(QLatin1Char('='))) {
        arguments << "-c" << "remote." + remote.toUtf8() + ".mirror=false";
    }
    // With "check", nothing in a submodule is pushed, but a commit that needs an unpushed one is refused.
    return arguments << "push" << "--porcelain" << "--progress" << "--no-follow-tags" << "--recurse-submodules=check";
}

void runPush(const GitRunner &git,
             const std::shared_ptr<Transfer> &transfer,
             const GitArguments &arguments,
             const QByteArray &target,
             const Repository::Callback<PushReport> &done)
{
    git.runTransfer(transfer, arguments, [=](const GitResult &result) {
        const QList<PushedRef> refs = parsePushedRefs(result.output);
        PushReport report{.rejection = firstRejection(refs), .error = result.error};
        const auto branch = std::ranges::find(refs, target, &PushedRef::target);
        if (report.rejection) {
            done(report);
        } else if (!result.ok() || branch == refs.end()) {
            done(std::unexpected(result.error));
        } else {
            report.wasUpToDate = branch->flag == '=';
            report.newTags = int(std::ranges::count_if(refs, [](const PushedRef &ref) {
                return ref.flag == '*' && ref.target.startsWith("refs/tags/");
            }));
            done(report);
        }
    });
}
}

void Repository::push(const PushOptions &options, const std::shared_ptr<Transfer> &transfer, Callback<PushReport> done) const
{
    const QByteArray target = "refs/heads/" + options.branch.toUtf8();
    GitArguments arguments = pushCommand(options.remote);
    if (options.setUpstream) {
        arguments << "--set-upstream";
    }
    if (!options.tags.isEmpty()) {
        arguments << "--atomic";
    }
    if (options.overwrite) {
        // Without the commit, Git would compare with the remote-tracking branch, which any fetch moves.
        arguments << "--force-with-lease=" + target + ':' + options.overwrite->remoteCommit;
    }
    arguments << "--" << options.remote.toUtf8() << options.source + ':' + target;
    for (const QByteArray &tag : options.tags) {
        arguments << tag + ':' + tag;
    }

    if (!options.overwrite) {
        runPush(m_git, transfer, arguments, target, done);
        return;
    }
    m_git.runChange({"rev-parse", "--verify", options.source}, [=, git = m_git](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (result.output.trimmed() != options.overwrite->localCommit) {
            done(std::unexpected(GitError{.command = {}, .output = i18n("“%1” has changed since the confirmation was shown.", QString::fromUtf8(options.source.sliced(qstrlen("refs/heads/"))))}));
        } else {
            runPush(git, transfer, arguments, target, done);
        }
    });
}

void Repository::deleteRemoteBranch(const Ref &branch, const QString &remote, const std::shared_ptr<Transfer> &transfer, Callback<PushReport> done) const
{
    const QByteArray name = remote.toUtf8();
    const QByteArray target = "refs/heads/" + branch.fullName.sliced(qsizetype(qstrlen("refs/remotes/")) + name.size() + 1);
    const GitArguments arguments = pushCommand(remote) << "--force-with-lease=" + target + ':' + branch.object << "--" << name << ':' + target;
    runPush(m_git, transfer, arguments, target, [=, git = m_git](const std::expected<PushReport, GitError> &result) {
        if (!result || !result->rejection || result->rejection->reason != PushRejection::Reason::Moved) {
            done(result);
            return;
        }
        // Git says the same whether the branch has moved or is gone.
        git.runTransfer(transfer, {"ls-remote", "--", name, target}, [=](const GitResult &remaining) {
            if (!remaining.ok() || remaining.output.contains(QByteArray('\t' + target + '\n'))) {
                done(result);
                return;
            }
            git.runChange({"update-ref", "--no-deref", "-d", branch.fullName, branch.object}, [done](const GitResult &pruned) {
                if (pruned.ok()) {
                    done(PushReport{.wasGone = true});
                } else {
                    done(std::unexpected(pruned.error));
                }
            });
        });
    });
}
