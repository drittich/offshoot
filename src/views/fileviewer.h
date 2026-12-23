#pragma once

#include "repository/diff.h"

#include <QWidget>

#include <optional>

class FindBar;
class GoToLineBar;
class ImageView;
class QLabel;
class QPushButton;
class QStackedLayout;
class TextView;

/// Shows one file or its diff as text or as a picture, or says in words what changed where neither would help.
class FileViewer : public QWidget
{
    Q_OBJECT

public:
    explicit FileViewer(QWidget *parent = nullptr);

    /// Shows a diff that was read with the current diffOptions(). If it is of the file already shown, stays at the same place.
    void showDiff(const ChangedFile &file, const FileDiff &diff);
    /// Shows the two versions of a changed image. A version that is not set doesn't exist.
    void showImageDiff(const ChangedFile &file, const FileDiff &diff, const std::optional<QByteArray> &before, const std::optional<QByteArray> &after);
    /// Shows a whole file. One that would be slow to display is only shown with @p evenIfLarge. Otherwise the user can ask for
    /// it: see loadLargeRequested().
    void showFile(const QByteArray &path, const QByteArray &contents, bool evenIfLarge = false);
    /// Shows only this text, for anything else.
    void showNotice(const QString &text);
    void clear();

    /// How the user wants diffs to be read. This stays when another file is shown.
    const DiffOptions &diffOptions() const;
    void setDiffOptions(const DiffOptions &options);

    /// Whether there is text, rather than a picture or a notice.
    bool showsText() const;
    /// Whether it is about a change, rather than a whole file.
    bool showsDiff() const;

    /// The text, visible only while there is some to show.
    TextView *textView() const;

    void startSearch();
    /// Whether there is a search for findNext() to continue.
    bool hasSearch() const;
    void findNext();
    void findPrevious();
    void startGoToLine();

Q_SIGNALS:
    /// The user wants to see a diff or file that was too large to be shown by itself.
    void loadLargeRequested();
    /// The user changed diffOptions(). The owner should read the diff again and show it, without clearing this first.
    void diffOptionsChanged();
    /// The user wants to see the change in the difftool.
    void difftoolRequested();
    /// What is shown, selected or chosen in it changed.
    void stateChanged();
    void contextMenuRequested(const QPoint &globalPosition);

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void showPage(QWidget *page);
    void goToLine(int number);

    TextView *m_text;
    ImageView *m_images;
    QWidget *m_imagePage;
    /// What else changed in an image file, such as its name.
    QLabel *m_imageNotice;
    QWidget *m_noticePage;
    QLabel *m_notice;
    QPushButton *m_loadButton;
    QStackedLayout *m_pages;
    QLabel *m_whitespaceNotice;
    FindBar *m_findBar;
    GoToLineBar *m_lineBar;

    DiffOptions m_options;
    /// The changed file shown, if any.
    std::optional<ChangedFile> m_file;
};
