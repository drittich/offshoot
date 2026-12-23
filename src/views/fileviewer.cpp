#include "views/fileviewer.h"

#include "views/pathtext.h"
#include "views/textview.h"

#include <KLocalizedString>

#include <QLabel>
#include <QPushButton>
#include <QStackedLayout>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
QString describeSubmodule(const ChangedFile &file, const FileDiff &diff)
{
    const QString oldCommit = QString::fromLatin1(file.oldId);
    QString newCommit = QString::fromLatin1(file.newId);
    if (newCommit.isEmpty()) {
        // Only the patch says which commit is checked out: "+Subproject commit <id>", then "-dirty" if files were changed.
        const auto line = std::ranges::find(diff.lines, DiffLine::Kind::Added, &DiffLine::kind);
        newCommit = line == diff.lines.end() ? oldCommit : QString::fromLatin1(diff.lineBytes(*line)).section(u' ', -1);
        const bool isDirty = newCommit.endsWith(QLatin1String("-dirty"));
        newCommit = newCommit.section(u'-', 0, 0);
        if (isDirty && newCommit == oldCommit) {
            return i18n("The submodule is still at commit %1, but has uncommitted changes.", newCommit);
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

/// Says what changed in a file whose diff has no lines to show.
QString describe(const ChangedFile &file, const FileDiff &diff)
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
        if (file.oldMode == 0) {
            return conflict + u' ' + i18n("The current branch doesn’t have it.");
        }
        return file.newMode == 0 ? conflict + u' ' + i18n("It is missing from the working directory.") : conflict;
    }

    QStringList sentences;
    if (file.status == Status::Renamed) {
        const QString oldName = pathText(file.oldPath);
        sentences << (diff.isBinary ? i18n("The file was renamed from %1.", oldName)
                                    : i18n("The file was renamed from %1. Its contents are the same.", oldName));
    }
    if (diff.isBinary) {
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
}

FileViewer::FileViewer(QWidget *parent)
    : QWidget(parent)
    , m_text(new TextView)
    , m_noticePage(new QWidget)
    , m_notice(new QLabel)
    , m_loadButton(new QPushButton(i18nc("@action:button", "Load Diff")))
    , m_layout(new QStackedLayout(this))
{
    m_text->setObjectName(QStringLiteral("diffText"));

    m_notice->setObjectName(QStringLiteral("diffNotice"));
    m_notice->setTextFormat(Qt::PlainText);
    m_notice->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_notice->setWordWrap(true);
    m_notice->setAlignment(Qt::AlignCenter);
    m_loadButton->setObjectName(QStringLiteral("loadDiff"));
    connect(m_loadButton, &QPushButton::clicked, this, &FileViewer::loadLargeRequested);

    auto *noticeLayout = new QVBoxLayout(m_noticePage);
    noticeLayout->addStretch();
    noticeLayout->addWidget(m_notice);
    noticeLayout->addWidget(m_loadButton, 0, Qt::AlignHCenter);
    noticeLayout->addStretch();

    m_layout->addWidget(m_text);
    m_layout->addWidget(m_noticePage);
    clear();
}

void FileViewer::showDiff(const ChangedFile &file, const FileDiff &diff)
{
    if (diff.isTooLarge) {
        showNotice(i18n("This diff is large, so it is not shown automatically. Lines added: %1. Lines removed: %2.", diff.addedLines, diff.removedLines));
        m_loadButton->show();
    } else if (diff.hasHunks() && file.oldMode != ChangedFile::submoduleMode && file.newMode != ChangedFile::submoduleMode) {
        m_text->setDiff(diff);
        m_layout->setCurrentWidget(m_text);
    } else {
        showNotice(describe(file, diff));
    }
}

void FileViewer::showNotice(const QString &text)
{
    m_text->setDiff({});
    m_notice->setText(text);
    m_loadButton->hide();
    m_layout->setCurrentWidget(m_noticePage);
}

void FileViewer::clear()
{
    showNotice({});
}

TextView *FileViewer::textView() const
{
    return m_text;
}
