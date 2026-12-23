#include "git/transfer.h"

#include "git/credentials.h"

#include <QProcess>
#include <QTimer>

#include <signal.h>

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;

namespace
{
/// How long Git gets to clean up before it is killed.
constexpr auto gracePeriod = 5s;

/// Signals a git process and everything it started.
void signalAll(const QProcess *process, int signal)
{
    const auto id = pid_t(process->processId());
    // GitRunner puts each git in a process group of its own. Until that has happened, there is only one process.
    if (id > 0 && ::kill(-id, signal) != 0) {
        ::kill(id, signal);
    }
}
}

void Transfer::cancel()
{
    if (m_isCancelled) {
        return;
    }
    m_isCancelled = true;
    if (m_process && m_process->state() != QProcess::NotRunning) {
        signalAll(m_process, SIGTERM);
        // The process, not this, is the context: it must end even if nobody waits for it any more.
        QTimer::singleShot(gracePeriod, m_process, [process = m_process.data()] {
            if (process->state() != QProcess::NotRunning) {
                signalAll(process, SIGKILL);
            }
        });
    }
    Q_EMIT cancelled();
}

bool Transfer::isCancelled() const
{
    return m_isCancelled;
}

void Transfer::setProcess(QProcess *process)
{
    m_process = process;
    m_unfinishedLine.clear();
}

void Transfer::receive(const QByteArray &output)
{
    m_unfinishedLine += output;
    const auto isLineEnd = [](char character) {
        return character == '\n' || character == '\r';
    };
    auto start = m_unfinishedLine.cbegin();
    // Only whole lines are passed on, since part of a password can't be recognised.
    for (auto end = std::find_if(start, m_unfinishedLine.cend(), isLineEnd); end != m_unfinishedLine.cend();
         end = std::find_if(start, m_unfinishedLine.cend(), isLineEnd)) {
        const QString line = QString::fromUtf8(QByteArrayView(start, end));
        Q_EMIT lineReceived(withoutCredentials(line), *end == '\r');
        start = end + 1;
    }
    m_unfinishedLine.remove(0, start - m_unfinishedLine.cbegin());
}
