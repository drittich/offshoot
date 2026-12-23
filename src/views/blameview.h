#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QWidget>

#include <memory>
#include <optional>

class FileViewer;
class QLabel;
class QToolBar;

/**
 * Shows a file with the author, date and commit beside each block of lines.
 *
 * From any line, the user can go on to the file as it was before that line's commit, and back.
 */
class BlameView : public QWidget
{
    Q_OBJECT

public:
    explicit BlameView(QWidget *parent = nullptr);

    /// Shows this file in place of the previous one. A commit never changes, so asking for the same one again keeps what
    /// is shown, even if the user has gone on to an earlier version. A file in the working directory is read again.
    void showFile(const std::shared_ptr<Repository> &repository, const BlamedFile &file);
    void clear();
    /// Stops reading, because nobody is looking. The next showFile() starts again.
    void stop();

    const BlameOptions &options() const;
    void setOptions(const BlameOptions &options);

    /// Whether the line with the cursor has an earlier version.
    bool hasPrevious() const;
    /// Goes to the file as it was before the commit of the line with the cursor, and to that line there.
    void showPrevious();
    bool canGoBack() const;
    /// Returns to where showPrevious() was called.
    void goBack();

    /// The commit that the line with the cursor comes from. Empty if it isn't committed or that isn't known yet.
    QString currentCommit() const;

    FileViewer *viewer() const;
    /// An empty tool bar above the text, for commands.
    QToolBar *toolBar() const;

Q_SIGNALS:
    void loadFailed(const GitError &error);
    /// The cursor is on another line, or something else is shown.
    void stateChanged();

private:
    /// A version of the file, with the line to go to.
    struct Place {
        BlamedFile file;
        int line = 1;
    };

    void goTo(const Place &place);
    /// Finds the file in its commit, unless it is on disk.
    void readFile();
    void showContents(const QByteArray &contents);
    /// Finds out who wrote the lines of the text shown.
    void readBlame();
    void showBlame(const Blame &blame);
    void readFailed(const GitError &error);
    void updateTitle();
    int currentLine() const;
    const Blame::Origin *currentOrigin() const;

    FileViewer *m_viewer;
    QToolBar *m_toolBar;
    QLabel *m_title;
    /// Says that the commits are still being read.
    QLabel *m_progress;

    std::shared_ptr<Repository> m_repository;
    BlameOptions m_options;
    /// What showFile() asked for.
    std::optional<BlamedFile> m_wanted;
    Place m_place;
    /// Where goBack() leads, latest last.
    QList<Place> m_back;
    /// Reading was stopped or failed.
    bool m_isIncomplete = false;

    /// Finds and reads the file.
    Request m_loading;
    /// Finds the line for showPrevious().
    Request m_findingLine;
    Request m_loadingBlame;
    QByteArray m_contents;
    std::optional<Blame> m_blame;
};
