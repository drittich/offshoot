#pragma once

#include "git/gitrunner.h"

#include <QString>
#include <QStringList>

#include <functional>

class QObject;

/// Gets what went wrong and is there to explain it to the user.
using ProgramFailed = std::function<void(const GitError &)>;

/**
 * Starts a program for the user and doesn't wait for it. The program goes on when the window closes, and even when the app
 * ends. @p failed is called if it can't be started or soon fails, unless @p context is gone by then. How a program ends after
 * it has been open for a while says nothing about whether it opened.
 */
void startProgram(const QString &program, const QStringList &arguments, const QString &directory, QObject *context, const ProgramFailed &failed);

/// Opens a file with the default application for its type. It is never run, even if it is a program.
void openWithDefaultApplication(const QString &path, QObject *context, const ProgramFailed &failed);

/**
 * Opens a file for editing. That takes the default application for its type, unless the file is text and the application
 * doesn't edit text, such as the browser for a web page. Then it is the default text editor.
 */
void openInEditor(const QString &path, QObject *context, const ProgramFailed &failed);

/// Opens the terminal chosen in the desktop's settings, or else one that is installed.
void openTerminal(const QString &directory, QObject *context, const ProgramFailed &failed);
