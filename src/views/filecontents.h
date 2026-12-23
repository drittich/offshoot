#pragma once

#include "git/request.h"
#include "repository/repository.h"

#include <QObject>

#include <memory>

class FileViewer;

/// Reads files of commits and shows them whole in a file viewer. Links and submodules are described.
class FileContents : public QObject
{
    Q_OBJECT

public:
    /// The viewer becomes the parent.
    explicit FileContents(FileViewer *viewer);

    /// Shows this file in place of the previous one.
    void show(const std::shared_ptr<Repository> &repository, const TreeFile &file);
    void clear();

Q_SIGNALS:
    void loadFailed(const GitError &error);

private:
    FileViewer *m_viewer;
    Request m_loading;
    QByteArray m_path;
    /// Kept until the user has decided whether to show the file if it is large.
    QByteArray m_contents;
};
