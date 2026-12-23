#include "repository/blame.h"

#include "repository/repository.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace
{
/// Reads a path as Git prints it: in quotes and with escapes if it has unusual characters.
QByteArray unquoted(const QByteArray &printed)
{
    if (printed.size() < 2 || !printed.startsWith('"') || !printed.endsWith('"')) {
        return printed;
    }
    static const QHash<char, char> escapes{{'a', '\a'}, {'b', '\b'}, {'t', '\t'}, {'n', '\n'}, {'v', '\v'}, {'f', '\f'}, {'r', '\r'}};
    QByteArray path;
    const qsizetype end = printed.size() - 1;
    for (qsizetype i = 1; i < end; ++i) {
        if (printed[i] != '\\') {
            path += printed[i];
        } else if (++i; printed[i] >= '0' && printed[i] <= '7') {
            path += char(printed.sliced(i, 3).toUInt(nullptr, 8));
            i += 2;
        } else {
            path += escapes.value(printed[i], printed[i]);
        }
    }
    return path;
}

/// Reads "git blame --porcelain", whatever chunks it arrives in.
class BlameParser
{
public:
    void add(const QByteArray &chunk)
    {
        m_pending += chunk;
        qsizetype start = 0;
        for (qsizetype end = m_pending.indexOf('\n'); end >= 0; end = m_pending.indexOf('\n', start)) {
            addLine(QByteArrayView(m_pending).sliced(start, end - start));
            start = end + 1;
        }
        m_pending.remove(0, start);
    }

    Blame blame;

private:
    void addLine(QByteArrayView line)
    {
        if (line.startsWith('\t')) {
            blame.contents += line.sliced(1);
            blame.contents += '\n';
            blame.lines.append({.origin = m_origins.value(m_commit), .number = m_number});
            m_isInHeader = false;
        } else if (!m_isInHeader) {
            // "<commit> <number in it> <number now>", and at the start of a group also its size.
            const QList<QByteArray> fields = line.toByteArray().split(' ');
            m_commit = fields.value(0);
            m_number = fields.value(1).toInt();
            m_previous.reset();
            m_isInHeader = true;
        } else if (line.startsWith("previous ")) {
            const QByteArray value = line.sliced(9).toByteArray();
            const qsizetype space = value.indexOf(' ');
            m_previous = FileRevision{.commit = QString::fromLatin1(value.first(space)), .path = unquoted(value.sliced(space + 1))};
        } else if (line.startsWith("filename ")) {
            // Git gives this, after any "previous", with a commit's first group, and with each one if the commit has several files.
            const bool isUncommitted = std::ranges::all_of(m_commit, [](char digit) { return digit == '0'; });
            m_origins.insert(m_commit, int(blame.origins.size()));
            blame.origins.append({.commit = isUncommitted ? QString() : QString::fromLatin1(m_commit), .path = unquoted(line.sliced(9).toByteArray()), .previous = m_previous});
        }
    }

    QByteArray m_pending;
    bool m_isInHeader = false;
    QByteArray m_commit;
    int m_number = 0;
    std::optional<FileRevision> m_previous;
    /// The origin given last for each commit.
    QHash<QByteArray, int> m_origins;
};

/// Finds a line of the new file in the old one, from "git diff -U0". A changed line becomes the one in the same place.
int oldLine(const QByteArray &diff, int line)
{
    int shift = 0;
    for (const QByteArray &header : diff.split('\n')) {
        if (!header.startsWith("@@ ")) {
            continue; // Lines of the files start with another character.
        }
        const QList<QByteArray> fields = header.split(' ');
        const auto range = [&fields](int field) {
            const QList<QByteArray> numbers = fields.value(field).sliced(1).split(',');
            return std::pair(numbers[0].toInt(), numbers.size() > 1 ? numbers[1].toInt() : 1);
        };
        const auto [oldStart, oldCount] = range(1);
        const auto [newStart, newCount] = range(2);
        // Where a side has no lines, its number is that of the line before.
        const int oldEnd = oldCount > 0 ? oldStart + oldCount : oldStart + 1;
        const int newEnd = newCount > 0 ? newStart + newCount : newStart + 1;
        if (line >= newEnd) {
            shift = oldEnd - newEnd;
        } else if (newCount > 0 && line >= newStart) {
            return std::max(1, oldCount > 0 ? oldStart + std::min(line - newStart, oldCount - 1) : oldStart);
        } else {
            break;
        }
    }
    return line + shift;
}
}

Request Repository::loadBlame(const BlamedFile &file, const BlameOptions &options, Callback<Blame> done) const
{
    GitArguments arguments{"blame", "--porcelain", "--no-progress", "--no-textconv", "--encoding=UTF-8"};
    if (options.ignoreWhitespace) {
        arguments << "-w";
    }
    if (options.detectMoved) {
        arguments << "-M";
    }
    if (options.detectCopied) {
        arguments << "-C";
    }
    if (!file.revision.isUncommitted()) {
        arguments << file.revision.commit.toLatin1();
    }
    arguments << "--" << file.path;

    const auto request = GitRunner::newRequest();
    const auto parser = std::make_shared<BlameParser>();
    const auto finished = [weak = std::weak_ptr(request), git = m_git, parser, done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        QByteArray ids;
        for (const Blame::Origin &origin : std::as_const(parser->blame.origins)) {
            if (!origin.commit.isEmpty()) {
                ids += origin.commit.toLatin1() + '\n';
            }
        }
        if (ids.isEmpty()) {
            done(std::move(parser->blame));
            return;
        }
        // Blame itself gives only the subjects.
        const GitArguments log{"log", "--no-walk=unsorted", "--stdin", "-z", "--format=%H%x00%h%x00%aN%x00%at%x00%B", "--no-show-signature", "--no-color", "--encoding=UTF-8"};
        const auto addCommits = [parser, done](const GitResult &result) {
            if (!result.ok()) {
                done(std::unexpected(result.error));
                return;
            }
            const QList<QByteArray> fields = result.output.split('\0');
            for (qsizetype i = 0; i + 4 < fields.size(); i += 5) {
                parser->blame.commits.insert(QString::fromLatin1(fields[i]),
                                             {.shortId = QString::fromLatin1(fields[i + 1]),
                                              .author = QString::fromUtf8(fields[i + 2]),
                                              .authorDate = QDateTime::fromSecsSinceEpoch(fields[i + 3].toLongLong()),
                                              .message = QString::fromUtf8(fields[i + 4]).trimmed()});
            }
            done(std::move(parser->blame));
        };
        git.run(weak.lock(), log, addCommits, {}, ids);
    };
    // Parsed as it arrives, so that a long file doesn't hold up the window at the end.
    m_git.run(request, arguments, finished, [parser](const QByteArray &chunk) { parser->add(chunk); });
    return Request(request);
}

Request Repository::loadPreviousLine(const Blame::Origin &origin, int line, Callback<int> done) const
{
    const FileRevision &previous = *origin.previous;
    GitArguments arguments{"diff",
                           "-U0",
                           "--inter-hunk-context=0",
                           "--text",
                           "--no-ext-diff",
                           "--no-textconv",
                           "--no-color",
                           previous.commit.toLatin1() + ':' + previous.path};
    if (origin.commit.isEmpty()) {
        arguments << "--" << ":(top,literal)" + origin.path;
    } else {
        arguments << origin.commit.toLatin1() + ':' + origin.path << "--";
    }
    const auto request = GitRunner::newRequest();
    m_git.run(request, arguments, [line, done](const GitResult &result) {
        if (result.ok()) {
            done(oldLine(result.output, line));
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}
