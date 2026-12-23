#include "repository/repository.h"

#include <QRegularExpression>

Request Repository::findCommit(const QString &text, Callback<CommitMatch> done) const
{
    // The arguments can't hold a NUL.
    const QByteArray name = text.toUtf8().replace('\0', QByteArray());
    const auto request = GitRunner::newRequest();
    m_git.run(request,
              {"rev-parse", "--verify", "--quiet", "--end-of-options", name + "^{commit}"},
              [weak = std::weak_ptr(request), git = m_git, name, done](const GitResult &result) {
                  // Something like ^main succeeds, but doesn't name a commit.
                  static const QRegularExpression fullId(QStringLiteral("^[0-9a-f]{40,64}$"));
                  const QString id = QString::fromLatin1(result.output).trimmed();
                  if (result.ok() && fullId.match(id).hasMatch()) {
                      done(CommitMatch{.id = id});
                      return;
                  }
                  static const QRegularExpression partialId(QStringLiteral("^[0-9a-fA-F]{4,64}$"));
                  if (!partialId.match(QString::fromUtf8(name)).hasMatch()) {
                      done(CommitMatch{});
                      return;
                  }
                  git.run(weak.lock(), {"rev-parse", "--disambiguate=" + name}, [done](const GitResult &result) {
                      done(CommitMatch{.isAmbiguous = result.output.count('\n') > 1});
                  });
              });
    return Request(request);
}
