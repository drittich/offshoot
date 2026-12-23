#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

namespace
{
/// The settings that say which lines of a message are comments.
struct CommentSettings {
    QString start = QStringLiteral("#");
    /// Git leaves comments in the message.
    bool areKept = false;
};

/// Reads what "git config --null --get-regexp" printed.
CommentSettings parseCommentSettings(const QByteArray &output)
{
    // Each entry is the name in lower case, a newline and the value. The last one of a name counts.
    CommentSettings settings;
    const QList<QByteArray> entries = output.split('\0');
    for (const QByteArray &entry : entries) {
        const qsizetype newline = entry.indexOf('\n');
        const QByteArray name = entry.first(qMax(newline, 0));
        const QByteArray value = entry.sliced(newline + 1);
        if (name == "commit.cleanup") {
            settings.areKept = value == "whitespace" || value == "verbatim";
        } else if (!name.isEmpty()) {
            settings.start = value == "auto" || value.isEmpty() ? QStringLiteral("#") : QString::fromUtf8(value);
        }
    }
    return settings;
}

QString messageText(const QByteArray &contents)
{
    return QString::fromUtf8(contents).replace(QLatin1String("\r\n"), QLatin1String("\n"));
}

/// The message that "git commit" would start with, or empty if Git hasn't prepared one.
QString preparedText(const QString &gitDirectory)
{
    QByteArray contents;
    // After a squash merge with conflicts there are both, and Git uses them in this order.
    for (const QString &name : {QStringLiteral("SQUASH_MSG"), QStringLiteral("MERGE_MSG")}) {
        QFile file(gitDirectory + QLatin1Char('/') + name);
        if (file.open(QIODevice::ReadOnly)) {
            contents += file.readAll();
        }
    }
    return messageText(contents);
}

/// The list of files that were in conflict, which Git adds as comments. Other lines that look like comments are part of
/// the message, such as the subject "#12 is fixed" of a commit being cherry-picked.
QStringList conflictComments(const QString &text, const QString &commentStart)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    qsizetype first = lines.lastIndexOf(commentStart + QStringLiteral(" Conflicts:"));
    if (first < 0) {
        return {};
    }
    qsizetype end = first;
    while (end < lines.size() && lines[end].startsWith(commentStart)) {
        ++end;
    }
    while (first > 0 && lines[first - 1].startsWith(commentStart)) {
        --first; // With commit.cleanup=scissors, a line to cut at comes before it.
    }
    return lines.sliced(first, end - first);
}
}

Request Repository::loadStartingMessage(Callback<StartingMessage> done) const
{
    const auto request = GitRunner::newRequest();
    const auto settingsRead = [done, root = m_root, prepared = preparedText(m_gitDirectory)](const QByteArray &path, const CommentSettings &comments) {
        if (!prepared.trimmed().isEmpty()) {
            done(StartingMessage{
                .text = prepared,
                .advice = comments.areKept ? QStringList() : conflictComments(prepared, comments.start),
                .isPrepared = true,
            });
            return;
        }
        if (path.isEmpty()) {
            done(StartingMessage{});
            return;
        }
        QFile file(QDir(root).absoluteFilePath(QFile::decodeName(path)));
        if (!file.open(QIODevice::ReadOnly)) {
            done(std::unexpected(GitError{.command = {}, .output = i18n("%1 could not be read: %2", file.fileName(), file.errorString())}));
            return;
        }
        StartingMessage result{.text = messageText(file.readAll())};
        const QStringList lines = result.text.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            if (!comments.areKept && line.startsWith(comments.start)) {
                result.advice << line;
            }
        }
        done(result);
    };
    m_git.run(request,
              {"config", "--null", "--type=path", "--get", "commit.template"},
              [weak = std::weak_ptr(request), git = m_git, done, settingsRead](const GitResult &result) {
                  // Exit code 1 means that it isn't set.
                  if (!result.ok() && result.exitCode != 1) {
                      done(std::unexpected(result.error));
                      return;
                  }
                  const QByteArray path = result.output.chopped(result.output.endsWith('\0') ? 1 : 0);
                  git.run(weak.lock(),
                          {"config", "--null", "--get-regexp", "^(commit\\.cleanup|core\\.comment(char|string))$"},
                          [done, settingsRead, path](const GitResult &result) {
                              if (result.ok() || result.exitCode == 1) {
                                  settingsRead(path, parseCommentSettings(result.output));
                              } else {
                                  done(std::unexpected(result.error));
                              }
                          });
              });
    return Request(request);
}

Request Repository::loadRecentMessages(const QString &commit, Callback<QStringList> done) const
{
    const auto request = GitRunner::newRequest();
    const GitArguments arguments{"log",
                                 "-z",
                                 "--format=%B",
                                 "--no-merges",
                                 "--max-count=30",
                                 "--no-show-signature",
                                 "--no-notes",
                                 "--no-color",
                                 "--encoding=UTF-8",
                                 commit.toLatin1(),
                                 "--"};
    m_git.run(request, arguments, [done](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
            return;
        }
        QStringList messages;
        const QList<QByteArray> entries = result.output.split('\0');
        for (const QByteArray &entry : entries) {
            if (const QString message = QString::fromUtf8(entry).trimmed(); !message.isEmpty() && !messages.contains(message)) {
                messages << message;
            }
        }
        done(messages);
    });
    return Request(request);
}

Request Repository::loadIsMerging(Callback<bool> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request, {"rev-parse", "--verify", "--quiet", "MERGE_HEAD"}, [done](const GitResult &result) {
        if (result.ok() || result.exitCode == 1) {
            done(result.ok());
        } else {
            done(std::unexpected(result.error));
        }
    });
    return Request(request);
}

void Repository::commitWith(const GitArguments &options, const QString &message, Callback<void> done) const
{
    // The message is always given as UTF-8, whatever the user's editor would write.
    m_git.runChange(
        GitArguments{"-c", "i18n.commitEncoding=UTF-8", "commit"} + options + GitArguments{"--file=-"},
        [done](const GitResult &result) {
            if (result.ok()) {
                done({});
            } else {
                done(std::unexpected(result.error));
            }
        },
        message.toUtf8() + '\n');
}

void Repository::commit(const QString &message, Callback<void> done) const
{
    Q_ASSERT(!message.isEmpty());
    commitWith({}, message, done);
}

void Repository::amend(const QString &commit, const QString &message, Callback<void> done) const
{
    Q_ASSERT(!message.isEmpty());
    m_git.runChange({"rev-parse", "--verify", "HEAD"}, [commit, message, done, repository = *this](const GitResult &result) {
        if (!result.ok()) {
            done(std::unexpected(result.error));
        } else if (const QString head = QString::fromLatin1(result.output.trimmed()); head != commit) {
            GitError error = result.error;
            error.output = i18n("The last commit has changed in the meantime: it was %1 and is now %2.", commit, head);
            done(std::unexpected(error));
        } else {
            repository.commitWith({"--amend"}, message, done);
        }
    });
}

void Repository::commitCorrection(CorrectionKind kind, const QString &target, Callback<void> done) const
{
    GitArguments arguments{"-c", "i18n.commitEncoding=UTF-8", "commit"};
    if (kind == CorrectionKind::Fixup) {
        arguments << "--fixup=" + target.toLatin1();
    } else {
        // Without a message, Git would add the user's template.
        arguments << "--squash=" + target.toLatin1() << "--message=";
    }
    change(arguments, done);
}

Request Repository::loadRemoteBranchesWith(const QString &commit, Callback<QStringList> done) const
{
    const auto request = GitRunner::newRequest();
    m_git.run(request,
              {"for-each-ref", "--format=%(refname:lstrip=2)", "--contains=" + commit.toLatin1(), "--exclude=refs/remotes/*/HEAD", "refs/remotes/"},
              [done](const GitResult &result) {
                  if (result.ok()) {
                      done(QString::fromUtf8(result.output).split(QLatin1Char('\n'), Qt::SkipEmptyParts));
                  } else {
                      done(std::unexpected(result.error));
                  }
              });
    return Request(request);
}
