#include "harness/testrepository.h"

#include "harness/environment.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTimeZone>

namespace
{
const QDateTime firstDate(QDate(2024, 1, 1), QTime(12, 0), QTimeZone::UTC);
}

TestRepository::TestRepository(const QString &name)
    : TestRepository(Existing{newTemporaryDirectory() + QLatin1Char('/') + name})
{
    QDir().mkpath(m_path);
    git({QStringLiteral("init"), QStringLiteral("--quiet")});
}

TestRepository::TestRepository(const Existing &existing)
    : m_path(existing.path)
    , m_clock(firstDate)
{
}

TestRepository TestRepository::at(const QString &path)
{
    return TestRepository(Existing{path});
}

QString TestRepository::path() const
{
    return m_path;
}

QString TestRepository::path(const QString &relativePath) const
{
    return m_path + QLatin1Char('/') + relativePath;
}

QString TestRepository::git(const QStringList &arguments) const
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QString date = m_clock.toString(Qt::ISODate);
    environment.insert(QStringLiteral("GIT_AUTHOR_DATE"), date);
    environment.insert(QStringLiteral("GIT_COMMITTER_DATE"), date);
    environment.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));

    QProcess process;
    process.setWorkingDirectory(m_path);
    process.setProcessEnvironment(environment);
    process.start(QStringLiteral("git"), arguments);
    if (!process.waitForFinished() || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        qFatal("git %s failed in %s: %s%s",
               qPrintable(arguments.join(QLatin1Char(' '))),
               qPrintable(m_path),
               process.readAllStandardError().constData(),
               qPrintable(process.errorString()));
    }
    QString output = QString::fromUtf8(process.readAllStandardOutput());
    if (output.endsWith(QLatin1Char('\n'))) {
        output.chop(1);
    }
    return output;
}

void TestRepository::write(const QString &relativePath, const QByteArray &content) const
{
    const QString filePath = path(relativePath);
    QDir().mkpath(QFileInfo(filePath).path());
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
        qFatal("Could not write %s: %s", qPrintable(filePath), qPrintable(file.errorString()));
    }
}

QString TestRepository::commit(const QString &subject, const QString &author)
{
    QString fileName = subject;
    fileName.replace(QLatin1Char('/'), QLatin1Char('_'));
    write(fileName + QStringLiteral(".txt"), subject.toUtf8() + '\n');
    git({QStringLiteral("add"), QStringLiteral("--all")});

    QStringList arguments{QStringLiteral("commit"), QStringLiteral("--quiet"), QStringLiteral("--message"), subject};
    if (!author.isEmpty()) {
        arguments << QStringLiteral("--author") << author;
    }
    git(arguments);
    m_clock = m_clock.addSecs(60);
    return id();
}

QString TestRepository::id(const QString &revision) const
{
    return git({QStringLiteral("rev-parse"), QStringLiteral("--verify"), revision});
}

void TestRepository::setHook(const QString &name, const QByteArray &script) const
{
    const QString hook = QStringLiteral(".git/hooks/") + name;
    write(hook, "#!/bin/sh\n" + script);
    QFile::setPermissions(path(hook), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

void TestRepository::hold() const
{
    // The time limit is only so that a failed test leaves nothing running.
    setHook(QStringLiteral("reference-transaction"),
            "cd \"$(git rev-parse --git-common-dir)\" || exit 1\n"
            "touch holding\n"
            "for i in $(seq 600); do [ -e released ] && exit 0; sleep 0.05; done\n"
            "exit 1\n");
}

bool TestRepository::isHolding() const
{
    return QFile::exists(path(QStringLiteral(".git/holding")));
}

void TestRepository::release() const
{
    write(QStringLiteral(".git/released"), {});
}
