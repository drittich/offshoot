#pragma once

#include <QStringList>

class MainWindow;

/// Sets the application's name, version and translation domain. Call once, after creating QApplication.
void setUpApplication();

/// Shows a main window as described by the command line (the first argument is the program's name).
/// The window deletes itself when it is closed, and the program ends with the last one.
MainWindow *launchMainWindow(const QStringList &arguments);
