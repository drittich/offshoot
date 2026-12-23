#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>

/**
 * A temporary repository driven with the real git. Any git command that fails aborts the test.
 *
 * Commits are dated a minute apart from 2024-01-01 12:00 UTC, so their ids are the same on every run.
 */
class TestRepository
{
public:
    /// Creates an empty repository in a new temporary directory, in a folder called @p name.
    explicit TestRepository(const QString &name = QStringLiteral("project"));

    /// Wraps a working tree that already exists, such as a linked worktree.
    static TestRepository at(const QString &path);

    QString path() const;
    /// The absolute path of something in the working tree.
    QString path(const QString &relativePath) const;

    /// Runs git in the working tree and returns its output without the final newline.
    QString git(const QStringList &arguments) const;

    /// Writes a file, creating its folders.
    void write(const QString &relativePath, const QByteArray &content) const;
    /// Changes a file named after the subject, commits everything and returns the new commit's id.
    QString commit(const QString &subject, const QString &author = {});
    /// The full id a revision resolves to.
    QString id(const QString &revision = QStringLiteral("HEAD")) const;

    /// Installs a hook, a shell script without its first line, replacing any of the same name.
    void setHook(const QString &name, const QByteArray &script) const;
    /// From now on, git waits before it changes any ref, until release() is called.
    void hold() const;
    /// Whether git is waiting because of hold().
    bool isHolding() const;
    void release() const;

private:
    struct Existing {
        QString path;
    };
    explicit TestRepository(const Existing &existing);

    QString m_path;
    QDateTime m_clock;
};
