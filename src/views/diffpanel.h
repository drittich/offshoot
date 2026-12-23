#pragma once

#include "git/request.h"
#include "repository/repository.h"
#include "views/filelist.h"

#include <QWidget>

#include <memory>
#include <optional>
#include <utility>

class FileViewer;
class QSplitter;
class QVBoxLayout;

/// The files that differ in one or more comparisons, beside the diff of the selected one.
class DiffPanel : public QWidget
{
    Q_OBJECT

public:
    struct Group {
        QString title;
        Comparison comparison;
        /// Shows only the file with this path. All files if empty.
        QByteArray path = {};
    };

    /// Where a diff that is shown came from.
    struct ShownDiff {
        Comparison comparison;
        ChangedFile file;
        /// How it was read. The viewer's own options may already be different while it is read again.
        DiffOptions options;
    };

    explicit DiffPanel(QWidget *parent = nullptr);

    /// Shows these comparisons in place of the previous ones. While the panel is hidden, it reads nothing.
    /// Commits never change, so asking for the same comparisons again keeps what is shown. If one of them involves
    /// uncommitted work, it reads them again, and what is shown stays until then.
    void showComparisons(const std::shared_ptr<Repository> &repository, const QList<Group> &groups);
    /// Shows how one file differs, without the list. If that involves uncommitted work, the diff is read again each time.
    void showFile(const std::shared_ptr<Repository> &repository, const Comparison &comparison, const ChangedFile &file);
    void clear();
    /// Shows a text in place of any comparisons.
    void showMessage(const QString &text);

    /// Puts a bar above the files and the diff.
    void addBar(QWidget *bar);

    /// Describes the diff in the viewer's text. Nothing if there is none, or if it is known to be outdated.
    std::optional<ShownDiff> shownDiff() const;
    /// Says that the diff shown is about to change. It stays until it has been read again, but shownDiff() is empty.
    void markOutdated();

    FileList *fileList() const;
    /// What the selected file is compared in, or nothing if no file is selected.
    std::optional<Comparison> selectedComparison() const;
    FileViewer *viewer() const;
    /// The border between the list and the diff, whose position the owner may want to remember.
    QSplitter *splitter() const;

Q_SIGNALS:
    void loadFailed(const GitError &error);

protected:
    void showEvent(QShowEvent *event) override;

private:
    void load();
    void loadNextGroup();
    /// Shows the file now selected, in place of the previous one.
    void showSelectedFile();
    /// Reads the selected file's diff, leaving the one shown until it is there.
    void readDiff();
    void readImages(const Comparison &comparison, const ChangedFile &file, const FileDiff &diff);
    void readFailed(const GitError &error);

    FileList *m_files;
    FileViewer *m_viewer;
    QSplitter *m_splitter;
    QVBoxLayout *m_layout;

    std::shared_ptr<Repository> m_repository;
    QList<Group> m_groups;
    /// The groups read so far. They are shown once all are there.
    QList<FileList::Group> m_loaded;
    /// The groups still have to be read, because the panel is hidden or reading something failed.
    bool m_needsLoading = false;
    Request m_loadingFiles;
    Request m_loadingDiff;
    /// The path and comparison of the file shown, or being read.
    std::optional<std::pair<QByteArray, Comparison>> m_shown;
    /// The size limit for it. 0 once the user has asked for it whatever its size.
    qsizetype m_sizeLimit = 0;
    std::optional<ShownDiff> m_shownDiff;
};
