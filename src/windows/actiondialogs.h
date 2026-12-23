#pragma once

#include <QString>
#include <QStringList>

#include <functional>

class MainWindow;
class QDialog;
class QWidget;

/// Opens a dialog about a change to the open repository. It closes if another repository is opened,
/// and is deleted when it closes.
void openActionDialog(MainWindow *window, QDialog *dialog);

/// What to ask before something that can lose work.
struct Confirmation {
    /// The question, naming what is affected: "Delete the branch “topic”?"
    QString question;
    /// What exactly will be lost.
    QString consequences;
    /// What will be lost, one per line, such as commits or files. A long list is cut short, with a count.
    QStringList items = {};
    /// The button that goes ahead, such as "Delete".
    QString button;
    /// Its Freedesktop icon name; may be empty.
    QString icon = {};
};

/// Asks, with Cancel as the default, and calls @p confirmed only if the user agrees. The question appears over
/// @p origin, the window in which the user started it, or by default over the main window.
void confirmAction(MainWindow *window, const Confirmation &confirmation, const std::function<void()> &confirmed, QWidget *origin = nullptr);
