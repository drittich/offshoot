#include "windows/externalprogram.h"

#include "git/outputfile.h"

#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KLocalizedString>
#include <KShell>

#include <QElapsedTimer>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>

#include <memory>

namespace
{
const QString plainText = QStringLiteral("text/plain");

/// Finds the default application for a type of file and passes on the path of its launcher entry, or nothing.
void findDefaultApplication(const QString &type, QObject *context, const std::function<void(const QString &)> &found)
{
    auto *query = new QProcess(context);
    const auto finish = [query, found] {
        query->disconnect();
        query->deleteLater();
        const QString entry = QString::fromUtf8(query->readAllStandardOutput()).trimmed();
        found(entry.isEmpty() ? QString() : QStandardPaths::locate(QStandardPaths::ApplicationsLocation, entry));
    };
    QObject::connect(query, &QProcess::finished, context, finish);
    QObject::connect(query, &QProcess::errorOccurred, context, finish, Qt::QueuedConnection);
    query->setStandardInputFile(QProcess::nullDevice());
    query->start(QStringLiteral("xdg-mime"), {QStringLiteral("query"), QStringLiteral("default"), type}, QIODevice::ReadOnly);
}

bool editsText(const QString &application)
{
    return !application.isEmpty() && KDesktopFile(application).desktopGroup().readXdgListEntry("MimeType").contains(plainText);
}

void openWith(const QString &application, const QString &path, QObject *context, const ProgramFailed &failed)
{
    if (application.isEmpty()) {
        openWithDefaultApplication(path, context, failed);
    } else {
        startProgram(QStringLiteral("gio"), {QStringLiteral("launch"), application, path}, QFileInfo(path).path(), context, failed);
    }
}
}

void startProgram(const QString &program, const QStringList &arguments, const QString &directory, QObject *context, const ProgramFailed &failed)
{
    auto *process = new QProcess; // Without a parent, because deleting it would end the program.
    process->setProgram(program);
    process->setArguments(arguments);
    process->setWorkingDirectory(directory);
    process->setStandardInputFile(QProcess::nullDevice());
    // Otherwise Ctrl+C in the terminal that the app was started from would end the program too.
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession);

    const auto output = std::make_shared<OutputFile>();
    QElapsedTimer sinceStart;
    sinceStart.start();
    const auto report = [process, context = QPointer(context), failed](const QString &explanation) {
        if (context) {
            const QStringList command = QStringList(process->program()) + process->arguments();
            failed({.command = command.join(QLatin1Char(' ')), .output = explanation});
        }
    };
    QObject::connect(process, &QProcess::finished, process, [process, output, sinceStart, report](int exitCode, QProcess::ExitStatus status) {
        constexpr qint64 startingTime = 10'000;
        process->deleteLater();
        if ((status == QProcess::NormalExit && exitCode == 0) || sinceStart.hasExpired(startingTime)) {
            return;
        }
        const QString printed = QString::fromLocal8Bit(output->read()).trimmed();
        report(!printed.isEmpty()              ? printed
                   : status == QProcess::CrashExit ? i18n("The program stopped unexpectedly.")
                                                   : i18n("The program ended with the exit code %1.", exitCode));
    });
    // Queued because it can fail before start() returns.
    QObject::connect(
        process,
        &QProcess::errorOccurred,
        process,
        [process, report](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                process->deleteLater();
                report(i18n("The program could not be started: %1", process->errorString()));
            }
        },
        Qt::QueuedConnection);
    output->start(process);
}

void openWithDefaultApplication(const QString &path, QObject *context, const ProgramFailed &failed)
{
    startProgram(QStringLiteral("xdg-open"), {path}, QFileInfo(path).path(), context, failed);
}

void openInEditor(const QString &path, QObject *context, const ProgramFailed &failed)
{
    const QMimeType type = QMimeDatabase().mimeTypeForFile(path);
    const bool isEmpty = type.inherits(QStringLiteral("application/x-zerosize"));
    if (!isEmpty && !type.inherits(plainText)) {
        openWithDefaultApplication(path, context, failed);
        return;
    }
    findDefaultApplication(type.name(), context, [=](const QString &usual) {
        if (editsText(usual)) {
            openWith(usual, path, context, failed);
        } else {
            findDefaultApplication(plainText, context, [=](const QString &editor) {
                openWith(editor, path, context, failed);
            });
        }
    });
}

void openTerminal(const QString &directory, QObject *context, const ProgramFailed &failed)
{
    // Read each time, because the user may have just chosen another one.
    const KConfig desktop(QStringLiteral("kdeglobals"), KConfig::NoGlobals);
    QStringList command = KShell::splitArgs(desktop.group(QStringLiteral("General")).readEntry("TerminalApplication", QString()));
    for (const char *name : {"konsole", "xdg-terminal-exec", "ptyxis", "gnome-terminal", "xterm"}) {
        if (command.isEmpty() && !QStandardPaths::findExecutable(QLatin1String(name)).isEmpty()) {
            command = {QLatin1String(name)};
        }
    }
    if (command.isEmpty()) {
        failed({.command = {}, .output = i18n("No terminal was found. Choose one in the system settings, under Default Applications.")});
        return;
    }
    const QString program = command.takeFirst();
    startProgram(program, command, directory, context, failed);
}
