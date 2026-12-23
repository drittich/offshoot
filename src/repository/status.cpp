#include "repository/status.h"
#include "repository/repository.h"

namespace
{
int modeFrom(const QByteArray &octal)
{
    return octal.toInt(nullptr, 8);
}

/// Splits off the fields before the path, which may contain spaces itself and becomes the last one.
QList<QByteArray> splitEntry(const QByteArray &entry, int fieldCount)
{
    QList<QByteArray> fields;
    qsizetype start = 0;
    while (fields.size() < fieldCount - 1) {
        const qsizetype space = entry.indexOf(' ', start);
        if (space < 0) {
            return {};
        }
        fields << entry.sliced(start, space - start);
        start = space + 1;
    }
    return fields << entry.sliced(start);
}
}

GitArguments statusCommand()
{
    return {"status", "--porcelain=v2", "-z", "--untracked-files=all", "--ignored=no", "--ignore-submodules=none", "--find-renames"};
}

WorkingTreeStatus parseStatus(const QByteArray &output)
{
    WorkingTreeStatus status;
    QList<ChangedFile> conflicted;
    QList<ChangedFile> untracked;
    const QList<QByteArray> entries = output.split('\0');
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const QByteArray &entry = entries[i];
        if (entry.startsWith("1 ") || entry.startsWith("2 ")) {
            // 1 <XY> <sub> <mode in HEAD> <in index> <on disk> <id in HEAD> <in index> <path>
            // 2 has the similarity before the path, and the old path as an entry of its own.
            const bool isRename = entry.startsWith('2');
            const QList<QByteArray> fields = splitEntry(entry, isRename ? 10 : 9);
            const QByteArray oldPath = isRename ? entries.value(++i) : QByteArray();
            if (fields.isEmpty() || fields[1].size() != 2) {
                continue;
            }
            const char staged = fields[1][0];
            const char unstaged = fields[1][1];
            const auto oldPathFor = [&oldPath](char letter) {
                return letter == 'R' ? oldPath : QByteArray();
            };
            if (staged != '.') {
                status.staged.append({
                    .status = changedFileStatus(staged),
                    .path = fields.last(),
                    .oldPath = oldPathFor(staged),
                    .oldMode = modeFrom(fields[3]),
                    .newMode = modeFrom(fields[4]),
                    .oldId = fields[6],
                    .newId = fields[7],
                });
            }
            if (unstaged != '.') {
                status.unstaged.append({
                    .status = changedFileStatus(unstaged),
                    .path = fields.last(),
                    .oldPath = oldPathFor(unstaged),
                    .oldMode = modeFrom(fields[4]),
                    .newMode = modeFrom(fields[5]),
                    .oldId = fields[7],
                    .newId = {},
                });
            }
        } else if (entry.startsWith("u ")) {
            // u <XY> <sub> <mode in base> <ours> <theirs> <on disk> <id in base> <ours> <theirs> <path>
            const QList<QByteArray> fields = splitEntry(entry, 11);
            if (!fields.isEmpty()) {
                conflicted.append({
                    .status = ChangedFile::Status::Conflicted,
                    .path = fields.last(),
                    .oldPath = {},
                    .oldMode = modeFrom(fields[4]),
                    .newMode = modeFrom(fields[6]),
                    .oldId = fields[8],
                    .newId = {},
                });
            }
        } else if (entry.startsWith("? ")) {
            untracked.append({.status = ChangedFile::Status::Untracked, .path = entry.sliced(2), .oldPath = {}, .oldId = {}, .newId = {}});
        }
    }
    // Conflicts come first, because they need attention.
    status.unstaged = conflicted + status.unstaged + untracked;
    return status;
}

Request Repository::loadStatus(Callback<WorkingTreeStatus> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request,
              statusCommand(),
              [done](const GitResult &result) {
                  if (result.ok()) {
                      done(parseStatus(result.output));
                  } else {
                      done(std::unexpected(result.error));
                  }
              });
    return Request(request);
}
