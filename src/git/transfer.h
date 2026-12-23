#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

class QProcess;

/**
 * One network operation, such as a fetch: what it prints while it runs, and the way to cancel it.
 *
 * It may run several commands, one after another. Cancelling stops the one that is running and keeps
 * any others from starting. The operation still ends by calling its callback.
 */
class Transfer : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    /**
     * Asks Git and everything it started, such as ssh and a password prompt, to end. Git then removes its
     * lock files and temporary files. If it hasn't ended after a few seconds, it is killed.
     */
    void cancel();
    bool isCancelled() const;

Q_SIGNALS:
    /// A command starts. The text is for display and contains no credentials.
    void commandStarted(const QString &command);
    /// A line of output, without credentials. If @p isProgress, the next line replaces it.
    void lineReceived(const QString &line, bool isProgress);
    void cancelled();

private:
    friend class GitRunner;
    void setProcess(QProcess *process);
    void receive(const QByteArray &output);

    QPointer<QProcess> m_process;
    /// The start of a line that hasn't ended yet.
    QByteArray m_unfinishedLine;
    bool m_isCancelled = false;
};
