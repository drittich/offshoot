#include "repository/tree.h"
#include "repository/repository.h"

#include <memory>

namespace
{
/// Reads "<mode> <type> <id>\t<path>".
TreeFile parseEntry(QByteArrayView entry)
{
    const qsizetype tab = entry.indexOf('\t');
    const QByteArrayView description = entry.first(tab);
    TreeFile file;
    file.kind = description.startsWith("120000") ? TreeFile::Kind::SymbolicLink
        : description.startsWith("160000")       ? TreeFile::Kind::Submodule
                                                 : TreeFile::Kind::File;
    file.id = description.sliced(description.lastIndexOf(' ') + 1).toByteArray();
    file.path = entry.sliced(tab + 1).toByteArray();
    return file;
}
}

Request Repository::loadTree(const QString &commit, Callback<QList<TreeFile>> done) const
{
    const auto request = GitRunner::newRequest();
    const auto files = std::make_shared<QList<TreeFile>>();
    const auto rest = std::make_shared<QByteArray>();
    m_git.run(
        request,
        {"ls-tree", "-r", "-z", "--full-tree", commit.toLatin1()},
        [files, done](const GitResult &result) {
            if (result.ok()) {
                done(std::move(*files));
            } else {
                done(std::unexpected(result.error));
            }
        },
        // Parsed as it arrives, so that a large tree doesn't hold up the window at the end.
        [files, rest](const QByteArray &chunk) {
            *rest += chunk;
            qsizetype start = 0;
            for (qsizetype end = rest->indexOf('\0'); end >= 0; end = rest->indexOf('\0', start)) {
                files->append(parseEntry(QByteArrayView(*rest).sliced(start, end - start)));
                start = end + 1;
            }
            rest->remove(0, start);
        });
    return Request(request);
}

Request Repository::loadTreeFile(const FileRevision &file, Callback<std::optional<TreeFile>> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"--literal-pathspecs", "ls-tree", "-z", "--full-tree", file.commit.toLatin1(), "--", file.path}, [done](const GitResult &result) {
        if (result.ok()) {
            const bool isMissing = result.output.isEmpty() || result.output.startsWith("040000"); // A folder has that name now.
            done(isMissing ? std::nullopt : std::optional(parseEntry(QByteArrayView(result.output).chopped(1))));
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}
