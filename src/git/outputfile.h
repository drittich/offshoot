#pragma once

#include <QByteArray>
#include <QTemporaryFile>

class QProcess;

/**
 * Collects what a program prints that may go on after the app has ended. With a pipe, the program would then be killed as soon
 * as it prints something.
 */
class OutputFile
{
public:
    /// Starts a process whose output and error output go here.
    void start(QProcess *process);
    /// The first part of what the program has printed. Call it once, when the program has ended.
    QByteArray read();

private:
    QTemporaryFile m_file;
};
