#include "views/fileviewer.h"

#include "repository/pathtext.h"
#include "views/findbar.h"
#include "views/gotolinebar.h"
#include "views/imageview.h"
#include "views/textview.h"

#include <KLocalizedString>

#include <QApplication>
#include <QContextMenuEvent>
#include <QLabel>
#include <QPushButton>
#include <QStackedLayout>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{
QString describeSubmodule(const ChangedFile &file, const FileDiff &diff)
{
    QString oldCommit = QString::fromLatin1(file.oldId);
    QString newCommit = QString::fromLatin1(file.newId);
    QString &onDisk = file.isFromDisk ? oldCommit : newCommit;
    if (onDisk.isEmpty()) {
        const QString &recorded = file.isFromDisk ? newCommit : oldCommit;
        // Only the patch says which commit is checked out: "+Subproject commit <id>", then "-dirty" if files were changed.
        const auto line = std::ranges::find(diff.lines, file.isFromDisk ? DiffLine::Kind::Removed : DiffLine::Kind::Added, &DiffLine::kind);
        onDisk = line == diff.lines.end() ? recorded : QString::fromLatin1(diff.lineBytes(*line)).section(u' ', -1);
        const bool isDirty = onDisk.endsWith(QLatin1String("-dirty"));
        onDisk = onDisk.section(u'-', 0, 0);
        if (isDirty && onDisk == recorded) {
            return i18n("The submodule is still at commit %1, but has uncommitted changes.", onDisk);
        }
    }
    if (file.newMode != ChangedFile::submoduleMode) {
        return file.newMode == 0 ? i18n("The submodule was removed. It was at commit %1.", oldCommit)
                                 : i18n("The submodule, which was at commit %1, was replaced by a file.", oldCommit);
    }
    if (file.oldMode != ChangedFile::submoduleMode) {
        return file.oldMode == 0 ? i18n("A submodule was added at commit %1.", newCommit) : i18n("The file was replaced by a submodule at commit %1.", newCommit);
    }
    if (oldCommit == newCommit) {
        return i18n("The submodule was moved from %1. It is still at commit %2.", pathText(file.oldPath), newCommit);
    }
    return i18n("The submodule changed from commit %1 to %2.", oldCommit, newCommit);
}

/// Whether the contents differ although the diff shows no lines, because it leaves out whitespace.
bool hasHiddenChange(const FileDiff &diff)
{
    // With a change of name or mode, there is a header, which gives the blob ids only if they differ.
    return !diff.isBinary && (diff.lines.isEmpty() || std::ranges::any_of(diff.lines, [&diff](const DiffLine &line) {
        return diff.lineBytes(line).startsWith("index ");
    }));
}

/// Says what changed in a file whose diff has no lines to show, other than the contents of a picture that is shown.
QString describe(const ChangedFile &file, const FileDiff &diff, bool ignoredWhitespace, bool isPictureShown = false)
{
    using Status = ChangedFile::Status;
    if (file.oldMode == ChangedFile::submoduleMode || file.newMode == ChangedFile::submoduleMode) {
        return describeSubmodule(file, diff);
    }
    if (file.status == Status::Untracked) {
        if (diff.lines.isEmpty()) {
            return file.path.endsWith('/') ? i18n("This untracked folder is a Git repository of its own.") : i18n("This untracked item is a link to a folder.");
        }
        return diff.isBinary ? i18n("This binary file is untracked.") : i18n("This untracked file is empty.");
    }
    if (file.status == Status::Conflicted) {
        const QString conflict = i18n("This file is in conflict.");
        if ((file.isFromDisk ? file.newMode : file.oldMode) == 0) {
            return conflict + u' ' + i18n("The current branch doesn’t have it.");
        }
        return (file.isFromDisk ? file.oldMode : file.newMode) == 0 ? conflict + u' ' + i18n("It is missing from the working directory.") : conflict;
    }

    const bool onlyWhitespace = ignoredWhitespace && file.oldMode != 0 && file.newMode != 0 && hasHiddenChange(diff);
    QStringList sentences;
    if (file.status == Status::Renamed) {
        const QString oldName = pathText(file.oldPath);
        sentences << (diff.isBinary || onlyWhitespace ? i18n("The file was renamed from %1.", oldName)
                                                    : i18n("The file was renamed from %1. Its contents are the same.", oldName));
    }
    if (isPictureShown) {
        // It speaks for itself.
    } else if (onlyWhitespace) {
        sentences << i18n("Only whitespace was changed.");
    } else if (diff.isBinary) {
        sentences << (file.status == Status::Added         ? i18n("This binary file was added.")
                          : file.status == Status::Deleted ? i18n("This binary file was deleted.")
                                                           : i18n("This binary file was changed."));
    } else if (file.status == Status::Added) {
        sentences << i18n("An empty file was added.");
    } else if (file.status == Status::Deleted) {
        sentences << i18n("An empty file was deleted.");
    }
    if (file.oldMode != 0 && file.newMode != 0 && file.oldMode != file.newMode) {
        const QString oldMode = QString::number(file.oldMode, 8);
        const QString newMode = QString::number(file.newMode, 8);
        constexpr int executable = 0111;
        if (file.status == Status::TypeChanged || (file.oldMode & executable) == (file.newMode & executable)) {
            sentences << i18n("The file mode changed from %1 to %2.", oldMode, newMode);
        } else if (file.newMode & executable) {
            sentences << i18n("The file mode changed from %1 to %2 (now executable).", oldMode, newMode);
        } else {
            sentences << i18n("The file mode changed from %1 to %2 (no longer executable).", oldMode, newMode);
        }
    }
    return sentences.join(QLatin1Char('\n'));
}

/// Whether laying out this text would hold up the window: it is long, or has a very long line.
bool isSlowToShow(const QByteArray &text)
{
    constexpr qsizetype quickSize = 1024 * 1024;
    constexpr qsizetype quickLine = 50'000;
    if (text.size() > quickSize) {
        return true;
    }
    for (qsizetype start = 0; start < text.size();) {
        const qsizetype newline = text.indexOf('\n', start);
        const qsizetype end = newline < 0 ? text.size() : newline;
        if (end - start > quickLine) {
            return true;
        }
        start = end + 1;
    }
    return false;
}
}

FileViewer::FileViewer(QWidget *parent)
    : QWidget(parent)
    , m_text(new TextView)
    , m_images(new ImageView)
    , m_imagePage(new QWidget)
    , m_imageNotice(new QLabel)
    , m_noticePage(new QWidget)
    , m_notice(new QLabel)
    , m_loadButton(new QPushButton)
    , m_pages(new QStackedLayout)
    , m_whitespaceNotice(new QLabel(i18n("Whitespace changes are not shown.")))
    , m_findBar(new FindBar(m_text))
    , m_lineBar(new GoToLineBar)
{
    m_text->setObjectName(QStringLiteral("diffText"));
    // The text and the bars give their context menus to this widget, which has one for all of them.
    m_text->setContextMenuPolicy(Qt::NoContextMenu);

    for (QLabel *notice : {m_notice, m_imageNotice}) {
        notice->setTextFormat(Qt::PlainText);
        notice->setTextInteractionFlags(Qt::TextSelectableByMouse);
        notice->setWordWrap(true);
        notice->setAlignment(Qt::AlignCenter);
    }
    m_notice->setObjectName(QStringLiteral("diffNotice"));
    m_imageNotice->setObjectName(QStringLiteral("imageNotice"));
    m_loadButton->setObjectName(QStringLiteral("loadDiff"));
    connect(m_loadButton, &QPushButton::clicked, this, &FileViewer::loadLargeRequested);

    auto *noticeLayout = new QVBoxLayout(m_noticePage);
    noticeLayout->addStretch();
    noticeLayout->addWidget(m_notice);
    noticeLayout->addWidget(m_loadButton, 0, Qt::AlignHCenter);
    noticeLayout->addStretch();
    auto *imageLayout = new QVBoxLayout(m_imagePage);
    imageLayout->setContentsMargins({});
    imageLayout->addWidget(m_imageNotice);
    imageLayout->addWidget(m_images, 1);
    // The viewer's keys work on these pages too.
    m_noticePage->setFocusPolicy(Qt::StrongFocus);
    m_imagePage->setFocusPolicy(Qt::StrongFocus);

    m_pages->addWidget(m_text);
    setFocusProxy(m_text);
    m_pages->addWidget(m_imagePage);
    m_pages->addWidget(m_noticePage);
    m_pages->setCurrentWidget(m_noticePage);

    m_whitespaceNotice->setObjectName(QStringLiteral("whitespaceIgnored"));
    m_whitespaceNotice->setAlignment(Qt::AlignCenter);
    for (QWidget *hidden : std::initializer_list<QWidget *>{m_whitespaceNotice, m_findBar, m_lineBar}) {
        hidden->hide();
    }
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_whitespaceNotice);
    layout->addLayout(m_pages, 1);
    layout->addWidget(m_findBar);
    layout->addWidget(m_lineBar);

    const auto focusPage = [this] {
        m_pages->currentWidget()->setFocus();
    };
    connect(m_findBar, &FindBar::closed, this, focusPage);
    connect(m_lineBar, &GoToLineBar::closed, this, focusPage);
    connect(m_lineBar, &GoToLineBar::lineChosen, this, &FileViewer::goToLine);
    connect(m_text, &TextView::copyAvailable, this, &FileViewer::stateChanged);
    clear();
}

void FileViewer::showDiff(const ChangedFile &file, const FileDiff &diff)
{
    const bool isSameFile = showsText() && m_file && m_file->path == file.path;
    if (diff.isTooLarge) {
        showNotice(i18n("This diff is large, so it is not shown automatically. Lines added: %1. Lines removed: %2.", diff.addedLines, diff.removedLines));
        m_loadButton->setText(i18nc("@action:button", "Load Diff"));
        m_loadButton->show();
    } else if (diff.hasHunks() && file.oldMode != ChangedFile::submoduleMode && file.newMode != ChangedFile::submoduleMode) {
        m_text->setDiff(diff, pathText(file.path), isSameFile);
        showPage(m_text);
    } else {
        showNotice(describe(file, diff, m_options.ignoreWhitespace));
    }
    m_file = file;
    m_whitespaceNotice->setVisible(m_options.ignoreWhitespace);
    Q_EMIT stateChanged();
}

void FileViewer::showImageDiff(const ChangedFile &file, const FileDiff &diff, const std::optional<QByteArray> &before, const std::optional<QByteArray> &after)
{
    showDiff(file, diff);
    if (m_images->setImages(before, after)) {
        m_imageNotice->setText(describe(file, diff, false, true));
        m_imageNotice->setVisible(!m_imageNotice->text().isEmpty());
        showPage(m_imagePage);
        Q_EMIT stateChanged();
    }
}

void FileViewer::showFile(const QByteArray &path, const QByteArray &contents, bool evenIfLarge)
{
    // Git's own test for a binary file.
    constexpr qsizetype examined = 8000;
    clear();
    if (ImageView::canShow(path) && m_images->setImage(contents)) {
        m_imageNotice->hide();
        showPage(m_imagePage);
    } else if (contents.isEmpty()) {
        showNotice(i18n("This file is empty."));
    } else if (QByteArrayView(contents).first(std::min(examined, contents.size())).contains('\0')) {
        showNotice(i18n("This is a binary file."));
    } else if (!evenIfLarge && isSlowToShow(contents)) {
        showNotice(i18n("This file is large, so it is not shown automatically."));
        m_loadButton->setText(i18nc("@action:button", "Load File"));
        m_loadButton->show();
    } else {
        m_text->setContents(contents, pathText(path));
        showPage(m_text);
    }
    Q_EMIT stateChanged();
}

void FileViewer::showNotice(const QString &text)
{
    m_file.reset();
    m_notice->setText(text);
    showPage(m_noticePage);
    m_loadButton->hide();
    m_text->clearText();
    m_images->clear();
    m_whitespaceNotice->hide();
    Q_EMIT stateChanged();
}

void FileViewer::showPage(QWidget *page)
{
    QWidget *previous = m_pages->currentWidget();
    const bool hadFocus = previous->hasFocus() || previous->isAncestorOf(QApplication::focusWidget());
    m_pages->setCurrentWidget(page);
    setFocusProxy(page);
    if (hadFocus) {
        page->setFocus();
    }
}

void FileViewer::clear()
{
    showNotice({});
}

const DiffOptions &FileViewer::diffOptions() const
{
    return m_options;
}

void FileViewer::setDiffOptions(const DiffOptions &options)
{
    if (std::exchange(m_options, options) != options) {
        Q_EMIT stateChanged();
        Q_EMIT diffOptionsChanged();
    }
}

bool FileViewer::showsText() const
{
    return m_pages->currentWidget() == m_text;
}

bool FileViewer::showsDiff() const
{
    return m_file.has_value();
}

TextView *FileViewer::textView() const
{
    return m_text;
}

void FileViewer::startSearch()
{
    m_lineBar->hide();
    m_findBar->open();
}

bool FileViewer::hasSearch() const
{
    return m_findBar->hasSearch();
}

void FileViewer::findNext()
{
    m_findBar->findNext();
}

void FileViewer::findPrevious()
{
    m_findBar->findPrevious();
}

void FileViewer::startGoToLine()
{
    m_findBar->hide();
    m_lineBar->open();
}

void FileViewer::goToLine(int number)
{
    if (m_text->goToLine(number)) {
        m_lineBar->close();
    } else if (showsDiff() && !m_options.entireFile) {
        m_lineBar->setMessage(i18n("Line %1 isn't shown. Show the entire file to go to it.", QString::number(number)));
    } else {
        m_lineBar->setMessage(i18n("The last line is %1.", QString::number(m_text->lastLine())));
    }
}

void FileViewer::contextMenuEvent(QContextMenuEvent *event)
{
    if (event->reason() == QContextMenuEvent::Mouse && showsText()) {
        m_text->moveCursorForMenu(event->globalPos()); // The menu's commands act on the line that was clicked.
    }
    Q_EMIT contextMenuRequested(event->globalPos());
}
