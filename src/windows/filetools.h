#pragma once

#include "git/request.h"
#include "repository/repository.h"
#include "windows/externalprogram.h"

#include <QObject>
#include <QString>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>

class CommandRegistry;
class DiffPanel;
class FileViewer;
class QWidget;

/**
 * A window's commands that open the selected file in other programs or save it: difftool, edit, open as temporary file and
 * save as. None of them holds up the window, and the programs stay open when it closes.
 */
class FileTools : public QObject
{
    Q_OBJECT

public:
    /// What can be opened of the selected file. Commands for the parts that are missing are disabled.
    struct Selection {
        std::optional<std::pair<Comparison, ChangedFile>> change;
        std::optional<StoredFile> stored;
        /// Where the file would be in the working tree.
        QByteArray workingPath;

        Selection() = default;
        Selection(const Comparison &comparison, const ChangedFile &file);
        explicit Selection(const TreeFile &file);
        /// The file selected in the panel, if any.
        explicit Selection(const DiffPanel *panel);
    };

    struct Context {
        CommandRegistry *commands;
        /// The list of files in which the keys work.
        QWidget *panel;
        /// The open repository, or null.
        std::function<std::shared_ptr<Repository>()> repository;
        std::function<Selection()> selected;
        std::function<void(const QString &message, const GitError &error)> showError;
    };

    /// Adds the commands to @p window. Their availability has to be updated when the selection changes.
    FileTools(QWidget *window, const Context &context);

    /// The commands in the order to show them in a menu.
    static QStringList commandIds();
    /// Makes the keys work in another list of files too.
    void addPanel(QWidget *panel);
    /// Lets a viewer that shows the selected file open the difftool.
    void addViewer(FileViewer *viewer);

private:
    void addCommands();
    void openDifftool();
    void edit();
    void openTemporary();
    void saveAs();
    /// Saves a version, which the window can go on without waiting for, and calls @p then if that worked.
    void save(const StoredFile &file, const QString &destination, const QString &failure, const std::function<void()> &then = {});
    /// What to do if a file can't be opened.
    ProgramFailed explain(const QString &name) const;

    QWidget *m_window;
    Context m_context;
    /// The files still being saved, by a number.
    std::map<int, Request> m_saving;
    int m_lastSave = 0;
};
