#include "repository/conflict.h"
#include "repository/diff.h"
#include "repository/repository.h"

#include <KLocalizedString>

#include <QRegularExpression>

#include <algorithm>

namespace
{
/// Calls @p then if the files are still in conflict between the same versions, or else @p done with an explanation.
void ifUnchanged(const GitRunner &git, const QList<Conflict> &conflicts, const Repository::Callback<void> &done, const std::function<void()> &then)
{
    git.runChange({"ls-files", "-z", "--unmerged"}, [=](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        const QList<Conflict> current = parseConflicts(result.output);
        if (std::ranges::all_of(conflicts, [&current](const Conflict &conflict) { return current.contains(conflict); })) {
            then();
        } else {
            done(std::unexpected(GitError{.command = {}, .output = i18n("The conflicts have changed since the confirmation was shown, so nothing was replaced.")}));
        }
    });
}

/// Whether the output of "git diff --check", after a newline, says that this file contains a conflict marker.
bool reportsMarker(const QByteArray &output, const QByteArray &path)
{
    const QByteArray start = '\n' + path + ':';
    for (qsizetype at = output.indexOf(start); at >= 0; at = output.indexOf(start, at + 1)) {
        qsizetype end = at + start.size();
        while (end < output.size() && output[end] >= '0' && output[end] <= '9') {
            ++end;
        }
        if (QByteArrayView(output).sliced(end).startsWith(": leftover conflict marker")) {
            return true;
        }
    }
    return false;
}
}

bool Conflict::isSubmodule() const
{
    return std::ranges::contains(std::initializer_list<int>{base.mode, ours.mode, theirs.mode}, ChangedFile::submoduleMode);
}

bool Conflict::canUseMergeTool() const
{
    constexpr int typeMask = 0170000;
    constexpr int regularFile = 0100000;
    return (ours.mode & typeMask) == regularFile && (theirs.mode & typeMask) == regularFile;
}

bool Conflict::canUse(ConflictSide side) const
{
    return !version(side).exists() || base.exists() || (ours.exists() && theirs.exists());
}

QList<Conflict> parseConflicts(const QByteArray &output)
{
    QList<Conflict> conflicts;
    const QList<QByteArray> entries = output.split('\0');
    for (const QByteArray &entry : entries) {
        const qsizetype tab = entry.indexOf('\t');
        const QList<QByteArray> fields = entry.first(qMax(tab, 0)).split(' ');
        if (fields.size() != 3) {
            continue;
        }
        const QByteArray path = entry.sliced(tab + 1);
        if (conflicts.isEmpty() || conflicts.last().path != path) {
            conflicts.append({.path = path});
        }
        Conflict &conflict = conflicts.last();
        const Conflict::Version version{.mode = fields[0].toInt(nullptr, 8), .id = fields[1]};
        if (fields[2] == "1") {
            conflict.base = version;
        } else if (fields[2] == "2") {
            conflict.ours = version;
        } else {
            conflict.theirs = version;
        }
    }
    return conflicts;
}

void Repository::useSide(const QList<Conflict> &conflicts, ConflictSide side, Callback<void> done) const
{
    QByteArray replaced; // The files to write to disk.
    QByteArray staged; // The entries that settle the conflicts in the index.
    QByteArray deleted;
    for (const Conflict &conflict : conflicts) {
        const Conflict::Version &version = conflict.version(side);
        if (version.exists()) {
            staged += QByteArray::number(version.mode, 8) + ' ' + version.id + " 0\t" + conflict.path + '\0';
        }
        if (conflict.isSubmodule()) {
            if (!version.exists()) {
                staged += "0 " + QByteArray(conflict.base.id.size(), '0') + "\t" + conflict.path + '\0';
            }
            continue; // Only the recorded commit changes. The submodule's own files are left alone.
        }
        (version.exists() ? replaced : deleted) += conflict.path + '\0';
    }

    const auto step = [git = m_git, done](const GitArguments &arguments, const QByteArray &input, const std::function<void()> &then) {
        if (input.isEmpty()) {
            then();
            return;
        }
        git.runChange(
            arguments,
            [done, then](const GitResult &result) {
                if (result.ok()) {
                    then();
                } else {
                    done(std::unexpected(result.error));
                }
            },
            input);
    };
    // The index comes after the files, so that a file which can't be written stays in conflict.
    const GitArguments write{"checkout-index", "--force", side == ConflictSide::Ours ? "--stage=2" : "--stage=3", "-z", "--stdin"};
    const GitArguments settle{"update-index", "-z", "--index-info"};
    const GitArguments remove{"--literal-pathspecs", "rm", "--force", "--quiet", "--pathspec-from-file=-", "--pathspec-file-nul"};
    ifUnchanged(m_git, conflicts, done, [=] {
        step(write, replaced, [=] {
            step(settle, staged, [=] {
                step(remove, deleted, [=] {
                    done({});
                });
            });
        });
    });
}

Request Repository::loadMergeTool(Callback<QString> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"config", "--null", "--get-regexp", "^merge\\.(gui)?tool$"}, [done](const GitResult &result) {
        if (!result.ok() && result.exitCode != 1) {
            done(std::unexpected(result.error));
            return;
        }
        QString tool;
        QString graphicalTool;
        const QList<QByteArray> entries = result.output.split('\0');
        for (const QByteArray &entry : entries) {
            // The name in lower case, a newline and the value. The last one of a name counts.
            if (const qsizetype newline = entry.indexOf('\n'); newline > 0) {
                (entry.startsWith("merge.gui") ? graphicalTool : tool) = QString::fromUtf8(entry.sliced(newline + 1));
            }
        }
        done(graphicalTool.isEmpty() ? tool : graphicalTool);
    });
    return Request(request);
}

void Repository::runMergeTool(const Conflict &conflict, Callback<MergeToolResult> done) const
{
    Q_ASSERT(conflict.canUseMergeTool());
    m_git.runChange({"--literal-pathspecs", "mergetool", "--gui", "--no-prompt", "--", conflict.path}, [git = m_git, conflict, done](const GitResult &tool) {
        // Its exit code doesn't say reliably whether the file was resolved, but the index does.
        git.runChange({"ls-files", "-z", "--unmerged"}, [conflict, done, tool](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            const bool isResolved = !std::ranges::contains(parseConflicts(result.output), conflict.path, &Conflict::path);
            done(MergeToolResult{.isResolved = isResolved, .output = tool.error.output});
        });
    });
}

Request Repository::loadConflictMarkers(const QList<QByteArray> &paths, Callback<QList<QByteArray>> done) const
{
    const auto request = GitRunner::newRequest();
    // Git knows which lines are new and how long the markers are in each file. It prints "<path>:<line>: leftover conflict
    // marker", with the exact path.
    const GitArguments check{"diff", "--check", "--ours", "--no-ext-diff", "--no-textconv", "--no-color", "--no-relative", "--ignore-submodules=all"};
    m_git.run(request, check, [paths, done, repository = *this](const GitResult &result) {
        if (!result.ok() && result.exitCode != 2) {
            done(std::unexpected(result.error));
            return;
        }
        // After a rename on both sides, Git's own markers are longer, and are in the index already, so it wouldn't report them.
        static const QRegularExpression marker(QStringLiteral("^(<{7,}|>{7,}) "), QRegularExpression::MultilineOption);
        constexpr qsizetype sizeLimit = 20'000'000;
        const QByteArray output = '\n' + result.output;
        QList<QByteArray> found;
        for (const QByteArray &path : paths) {
            if (reportsMarker(output, path) || marker.match(QString::fromLatin1(repository.readWorkingFile(path, sizeLimit).value_or(QByteArray()))).hasMatch()) {
                found << path;
            }
        }
        done(found);
    });
    return Request(request);
}
