#include "git/outputfile.h"

#include <QFile>
#include <QProcess>

void OutputFile::start(QProcess *process)
{
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setStandardOutputFile(m_file.open() ? m_file.fileName() : QProcess::nullDevice());
    process->start(QIODevice::ReadOnly);
    if (m_file.isOpen()) {
        // The program and this object have it open by now, so nothing is left behind whichever of them ends first.
        QFile::remove(m_file.fileName());
    }
}

QByteArray OutputFile::read()
{
    constexpr qint64 enoughToExplain = 64 * 1024;
    return m_file.isOpen() ? m_file.read(enoughToExplain) : QByteArray();
}
