#pragma once

#include <QStringList>

#include <memory>

class MainWindow;

/// Sets the application's name, version and translation domain. Call once, after creating QApplication.
void setUpApplication();

/// Shows a main window as described by the command line (the first argument is the program's name).
std::unique_ptr<MainWindow> launchMainWindow(const QStringList &arguments);
