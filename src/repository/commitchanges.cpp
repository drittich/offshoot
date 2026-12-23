#include "repository/repository.h"

#include <KLocalizedString>

#include <QDir>
#include <QFile>

Request Repository::loadCommitTemplate(Callback<CommitTemplate> done) const
{
    const auto request = GitRunner::newRequest();
    const auto settingsRead = [done, root = m_root](const QByteArray &path, const QByteArray &settings) {
        QFile file(QDir(root).absoluteFilePath(QFile::decodeName(path)));
        if (!file.open(QIODevice::ReadOnly)) {
            done(std::unexpected(GitError{.command = {}, .output = i18n("%1 could not be read: %2", file.fileName(), file.errorString())}));
            return;
        }
        CommitTemplate result{.text = QString::fromUtf8(file.readAll()), .advice = {}};

        // Each entry is the name in lower case, a newline and the value. The last one of a name counts.
        QString commentStart = QStringLiteral("#");
        bool keepsComments = false;
        for (const QByteArray &entry : settings.split('\0')) {
            const qsizetype newline = entry.indexOf('\n');
            const QByteArray name = entry.first(qMax(newline, 0));
            const QByteArray value = entry.sliced(newline + 1);
            if (name == "commit.cleanup") {
                keepsComments = value == "whitespace" || value == "verbatim";
            } else if (!name.isEmpty()) {
                commentStart = value == "auto" || value.isEmpty() ? QStringLiteral("#") : QString::fromUtf8(value);
            }
        }
        const QStringList lines = result.text.split(QLatin1Char('\n'));
        for (const QString &line : lines) {
            if (!keepsComments && line.startsWith(commentStart)) {
                result.advice << line;
            }
        }
        done(result);
    };
    m_git.run(request,
              {"config", "--null", "--type=path", "--get", "commit.template"},
              [weak = std::weak_ptr(request), git = m_git, done, settingsRead](const GitResult &result) {
                  const QByteArray path = result.output.chopped(result.output.endsWith('\0') ? 1 : 0);
                  if (result.exitCode == 1 || (result.ok() && path.isEmpty())) {
                      done(CommitTemplate{}); // It isn't set.
                      return;
                  }
                  if (!result.ok()) {
                      done(std::unexpected(result.error));
                      return;
                  }
                  git.run(weak.lock(),
                          {"config", "--null", "--get-regexp", "^(commit\\.cleanup|core\\.comment(char|string))$"},
                          [done, settingsRead, path](const GitResult &result) {
                              if (result.ok() || result.exitCode == 1) {
                                  settingsRead(path, result.output);
                              } else {
                                  done(std::unexpected(result.error));
                              }
                          });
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

void Repository::commit(const QString &message, Callback<void> done) const
{
    Q_ASSERT(!message.isEmpty());
    // The message is always given as UTF-8, whatever the user's editor would write.
    m_git.runChange(
        {"-c", "i18n.commitEncoding=UTF-8", "commit", "--file=-"},
        [done](const GitResult &result) {
            if (result.ok()) {
                done({});
            } else {
                done(std::unexpected(result.error));
            }
        },
        message.toUtf8() + '\n');
}
