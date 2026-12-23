#include "repository/filehistory.h"

#include "repository/historyparser.h"
#include "repository/repository.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>

namespace
{
/// A commit with the files it changed, as "git log --name-status" lists them.
struct Change {
    struct File {
        /// One letter, or for a merge one for each parent.
        QByteArray status;
        QByteArray path;
        /// Set only for a renamed or copied file.
        QByteArray oldPath;
    };

    QByteArray commit;
    QList<QByteArray> parents;
    QList<File> files;
};

/// Options for a list that parseChanges() can read. They override the settings that would change it.
const GitArguments changeFormat{"--format=%x01%H%x00%P", "-z", "--name-status", "--root", "--ignore-submodules=none", "--no-show-signature", "--no-color"};

QList<Change> parseChanges(const QByteArray &output)
{
    QList<Change> changes;
    const QList<QByteArray> fields = output.split('\0');
    for (qsizetype i = 0; i < fields.size(); ++i) {
        // Git separates a commit from its files in different ways, depending on the options.
        const QByteArray field = fields[i].startsWith('\n') ? fields[i].sliced(1) : fields[i];
        if (field.startsWith('\x01')) {
            const QByteArray parents = fields.value(++i);
            changes.append({.commit = field.sliced(1), .parents = parents.isEmpty() ? QList<QByteArray>() : parents.split(' '), .files = {}});
        } else if (!field.isEmpty() && !changes.isEmpty()) {
            Change::File file{.status = field.first(1), .path = fields.value(++i), .oldPath = {}};
            if (file.status == "R" || file.status == "C") {
                file.oldPath = std::exchange(file.path, fields.value(++i));
            } else {
                file.status = field;
            }
            changes.last().files.append(file);
        }
    }
    return changes;
}

QByteArray pathspec(const QByteArray &path)
{
    return ":(top,literal)" + path;
}

/// The names a file has had, latest first, with the commits that changed one into the next.
class Names
{
public:
    explicit Names(const QByteArray &latest)
        : m_names{latest}
    {
    }

    /// Adds what "git log --follow" found.
    void addRenames(const QList<Change> &changes)
    {
        for (const Change &change : changes) {
            for (const Change::File &file : change.files) {
                // The original of a copy is another file, which can live on beside it.
                if (file.status != "R") {
                    continue;
                }
                if (file.path == m_names.last()) {
                    m_renames.insert(change.commit, m_names.size() - 1);
                    m_names.append(file.oldPath);
                    continue;
                }
                // The same rename may have been made on two branches.
                for (qsizetype age = 0; age + 1 < m_names.size(); ++age) {
                    if (file.path == m_names[age] && file.oldPath == m_names[age + 1]) {
                        m_renames.insert(change.commit, age);
                        break;
                    }
                }
            }
        }
    }

    GitArguments pathspecs() const
    {
        GitArguments arguments;
        for (const QByteArray &name : m_names) {
            if (const QByteArray argument = pathspec(name); !arguments.contains(argument)) {
                arguments << argument;
            }
        }
        return arguments;
    }

    /**
     * Finds the file's name in each commit that changed it. The others changed only an unrelated file that had one of
     * the names at another time: what the name can be depends on the renames before and after the commit.
     *
     * @p changes must be in topological order, with parents rewritten to the closest ones in the list.
     */
    QList<std::pair<QByteArray, QByteArray>> match(const QList<Change> &changes) const
    {
        const qsizetype oldest = m_names.size() - 1;
        // The range of positions in m_names that each commit can use.
        QHash<QByteArray, qsizetype> latest;
        for (const Change &change : changes) {
            const qsizetype own = latest.value(change.commit);
            const qsizetype before = m_renames.contains(change.commit) ? std::max(own, m_renames[change.commit] + 1) : own;
            for (const QByteArray &parent : change.parents) {
                qsizetype &known = latest[parent];
                known = std::max(known, before);
            }
        }
        QHash<QByteArray, qsizetype> earliest;
        for (auto change = changes.crbegin(); change != changes.crend(); ++change) {
            qsizetype own = m_renames.value(change->commit, oldest);
            for (const QByteArray &parent : change->parents) {
                own = std::min(own, earliest.value(parent, oldest));
            }
            earliest.insert(change->commit, own);
        }

        QList<std::pair<QByteArray, QByteArray>> matches;
        for (const Change &change : changes) {
            std::optional<QByteArray> match;
            for (qsizetype age = latest.value(change.commit); age <= earliest.value(change.commit); ++age) {
                const auto file = std::ranges::find(change.files, m_names[age], &Change::File::path);
                if (file == change.files.end()) {
                    continue;
                }
                const bool isDeleted = file->status.count('D') == file->status.size();
                if (!isDeleted || !match) {
                    match = m_names[age];
                }
                if (!isDeleted) {
                    break;
                }
            }
            if (match) {
                matches.append({change.commit, *match});
            }
        }
        return matches;
    }

private:
    QList<QByteArray> m_names;
    /// For each commit with a rename, the position in m_names of the new name.
    QHash<QByteArray, qsizetype> m_renames;
};

/**
 * Reads the history of a file in several steps.
 *
 * "git log --follow" alone isn't enough. It goes only backwards in time, and because it looks for one name at a
 * time, it can miss changes made on a branch where the file still had, or already had, another one. So it only
 * supplies the names, and a second search finds the commits.
 */
class FileHistoryReader : public std::enable_shared_from_this<FileHistoryReader>
{
public:
    FileHistoryReader(const GitRunner &git, const std::shared_ptr<Request::State> &request, const FileRevision &file, Repository::Callback<FileHistory> done)
        : m_git(git)
        , m_request(request)
        , m_file(file)
        , m_done(std::move(done))
        , m_commit(file.commit.toLatin1())
        , m_path(file.path)
    {
    }

    void start(const QString &head)
    {
        run({"log", "-1", "--no-follow", "--format=%H", "--no-show-signature", m_commit, "--", pathspec(m_path)}, [this, head](const QByteArray &output) {
            m_history.latestChange = QString::fromLatin1(output.trimmed());
            if (m_history.latestChange.isEmpty()) {
                m_done(m_history);
            } else if (head.isEmpty() || head == m_file.commit) {
                m_startsAtHead = !head.isEmpty();
                readNames();
            } else {
                goToHead(head.toLatin1());
            }
        });
    }

private:
    using Next = std::function<void(const QByteArray &output)>;

    /// Runs a command and goes on with its output, or reports the failure.
    void run(const GitArguments &arguments, const Next &next, const QByteArray &input = {})
    {
        const auto finished = [self = shared_from_this(), next](const GitResult &result) {
            if (result.ok()) {
                next(result.output);
            } else {
                self->m_done(std::unexpected(result.error));
            }
        };
        if (const auto request = m_request.lock()) {
            m_git.run(request, arguments, finished, {}, input);
        }
    }

    /// Starts from HEAD instead, with the name the file has there, if the revision is part of its history.
    void goToHead(const QByteArray &head)
    {
        const auto finished = [self = shared_from_this(), head](const GitResult &result) {
            if (result.ok()) {
                self->m_startsAtHead = true;
                self->findNextName(self->m_commit, head);
            } else if (result.exitCode == 1) {
                self->readNames();
            } else {
                self->m_done(std::unexpected(result.error));
            }
        };
        if (const auto request = m_request.lock()) {
            m_git.run(request, {"merge-base", "--is-ancestor", m_commit, head}, finished);
        }
    }

    /// Looks for the first commit after @p from that renamed the file, and continues from there.
    void findNextName(const QByteArray &from, const QByteArray &head)
    {
        const GitArguments arguments = GitArguments{"log", "--no-follow", "--full-history", "--topo-order", "--no-renames", "--diff-filter=D"} + changeFormat;
        run(arguments + GitArguments{from + ".." + head, "--", pathspec(m_path)}, [this, head](const QByteArray &output) {
            QByteArray deletions;
            const QList<Change> changes = parseChanges(output);
            for (const Change &change : changes) {
                if (std::ranges::contains(change.files, m_path, &Change::File::path)) {
                    deletions += change.commit + '\n';
                }
            }
            if (deletions.isEmpty()) {
                m_commit = head;
                readNames();
                return;
            }
            const GitArguments arguments = GitArguments{"log", "--no-walk=unsorted", "--stdin", "-M", "--diff-filter=R"} + changeFormat;
            run(
                arguments,
                [this, head](const QByteArray &output) {
                    const QList<Change> renames = parseChanges(output);
                    for (auto change = renames.crbegin(); change != renames.crend(); ++change) {
                        const auto file = std::ranges::find(change->files, m_path, &Change::File::oldPath);
                        if (file != change->files.end()) {
                            m_path = file->path;
                            findNextName(change->commit, head);
                            return;
                        }
                    }
                    m_commit = head; // It was only deleted.
                    readNames();
                },
                deletions);
        });
    }

    void readNames()
    {
        const GitArguments arguments = GitArguments{"log", "--follow", "--topo-order", "--diff-filter=R"} + changeFormat;
        run(arguments + GitArguments{m_commit, "--", pathspec(m_path)}, [this](const QByteArray &output) {
            Names names(m_path);
            names.addRenames(parseChanges(output));
            findCommits(names);
        });
    }

    void findCommits(const Names &names)
    {
        const GitArguments arguments = GitArguments{"log", "--no-follow", "--full-history", "--parents", "--topo-order", "-c", "--no-renames"} + changeFormat;
        run(arguments + GitArguments{m_commit, "--"} + names.pathspecs(), [this, names](const QByteArray &output) {
            QByteArray ids;
            m_history.paths.clear();
            for (const auto &[commit, path] : names.match(parseChanges(output))) {
                ids += commit + '\n';
                m_history.paths.insert(QString::fromLatin1(commit), path);
            }
            if (m_startsAtHead && !m_history.paths.contains(m_history.latestChange)) {
                // Another file has the name now.
                m_startsAtHead = false;
                m_commit = m_file.commit.toLatin1();
                m_path = m_file.path;
                readNames();
                return;
            }
            m_history.pathAtHead = m_startsAtHead ? m_path : QByteArray();
            if (ids.isEmpty()) {
                m_done(m_history);
            } else {
                readCommits(ids);
            }
        });
    }

    void readCommits(const QByteArray &ids)
    {
        run(
            {"log", "--no-walk=unsorted", "--stdin", "-z", historyFormat, "--no-show-signature", "--no-color", "--encoding=UTF-8"},
            [this](const QByteArray &output) {
                m_history.commits = HistoryParser().add(output);
                m_done(m_history);
            },
            ids);
    }

    GitRunner m_git;
    std::weak_ptr<Request::State> m_request;
    FileRevision m_file;
    Repository::Callback<FileHistory> m_done;

    /// Where the search starts, and the file's name there.
    QByteArray m_commit;
    QByteArray m_path;
    bool m_startsAtHead = false;
    FileHistory m_history;
};
}

Request Repository::loadFileHistory(const FileRevision &file, const Head &head, Callback<FileHistory> done) const
{
    const auto request = GitRunner::newRequest();
    std::make_shared<FileHistoryReader>(m_git, request, file, std::move(done))->start(head.commit);
    return Request(request);
}
