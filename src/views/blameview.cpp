#include "views/blameview.h"

#include "repository/pathtext.h"
#include "views/fileviewer.h"
#include "views/textview.h"

#include <KLocalizedString>

#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QToolBar>
#include <QVBoxLayout>

#include <utility>

namespace
{
/// Files over this many bytes are only described.
constexpr qsizetype sizeLimit = 50 * 1024 * 1024;

/// The contents without what Git may change when it reads a file from disk, and without the last newline.
QByteArray comparable(QByteArray contents)
{
    contents.replace("\r\n", "\n");
    if (contents.endsWith('\n')) {
        contents.chop(1);
    }
    return contents;
}

LineNote noteFor(const Blame &blame, const QString &commit)
{
    LineNote note;
    if (commit.isEmpty()) {
        const QString text = i18n("Not committed yet");
        note.columns = {text, {}, {}};
        note.description = text;
        note.toolTip = text;
        return note;
    }
    const Blame::Commit details = blame.commits.value(commit);
    const QString date = QLocale().toString(details.authorDate.date(), QLocale::ShortFormat);
    note.columns = {details.author, date, details.shortId};
    note.description = QStringList{details.author, date, details.shortId, details.message.section(u'\n', 0, 0)}.join(QStringLiteral(", "));
    const QString heading = i18nc("commit id, author, date", "%1, %2, %3", details.shortId, details.author, QLocale().toString(details.authorDate, QLocale::ShortFormat));
    note.toolTip = QStringLiteral("<p>%1</p><p style=\"white-space: pre-wrap\">%2</p>").arg(heading.toHtmlEscaped(), details.message.toHtmlEscaped());
    return note;
}
}

BlameView::BlameView(QWidget *parent)
    : QWidget(parent)
    , m_viewer(new FileViewer)
    , m_toolBar(new QToolBar)
    , m_title(new QLabel)
    , m_progress(new QLabel(i18n("Reading who changed each line…")))
{
    setObjectName(QStringLiteral("blameView"));
    setFocusProxy(m_viewer);
    m_viewer->textView()->setAccessibleName(i18n("Lines with the commits they come from"));
    m_title->setObjectName(QStringLiteral("blamedRevision"));
    m_title->setTextFormat(Qt::PlainText);
    // A long path must not make the window wider.
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_progress->setObjectName(QStringLiteral("blameProgress"));
    m_progress->hide();
    m_toolBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(6, 0, 0, 0);
    bar->addWidget(m_title, 1);
    bar->addWidget(m_progress);
    bar->addWidget(m_toolBar);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addLayout(bar);
    layout->addWidget(m_viewer, 1);

    connect(m_viewer, &FileViewer::loadLargeRequested, this, [this] {
        m_viewer->showFile(m_place.file.path, m_contents, true);
        readBlame();
    });
    connect(m_viewer->textView(), &TextView::cursorPositionChanged, this, &BlameView::stateChanged);
}

void BlameView::showFile(const std::shared_ptr<Repository> &repository, const BlamedFile &file)
{
    const bool isSame = m_wanted == file && m_repository == repository;
    if (isSame && !m_isIncomplete && (!file.revision.isUncommitted() || canGoBack())) {
        return;
    }
    if (!isSame) {
        m_repository = repository;
        m_wanted = file;
        m_back.clear();
        goTo({.file = file});
        return;
    }
    if (m_viewer->showsText()) {
        m_place.line = currentLine();
    }
    if (m_place.file.revision.isUncommitted() && m_viewer->showsText()) {
        // The text stays until it is known whether it has changed.
        m_isIncomplete = false;
        readFile();
    } else {
        goTo(m_place);
    }
}

void BlameView::clear()
{
    m_wanted.reset();
    m_place = {};
    m_back.clear();
    m_isIncomplete = false;
    m_loading.cancel();
    m_findingLine.cancel();
    m_loadingBlame.cancel();
    m_progress->hide();
    m_blame.reset();
    m_contents.clear();
    m_viewer->clear();
    updateTitle();
    Q_EMIT stateChanged();
}

void BlameView::stop()
{
    m_loading.cancel();
    m_findingLine.cancel();
    m_loadingBlame.cancel();
    m_progress->hide();
    m_isIncomplete = m_wanted && !m_blame;
}

void BlameView::goTo(const Place &place)
{
    m_place = place;
    m_isIncomplete = false;
    m_loading.cancel();
    m_findingLine.cancel();
    m_loadingBlame.cancel();
    m_progress->hide();
    m_blame.reset();
    m_contents.clear();
    m_viewer->clear();
    updateTitle();
    readFile();
    Q_EMIT stateChanged();
}

void BlameView::readFile()
{
    const BlamedFile &file = m_place.file;
    if (file.revision.isUncommitted()) {
        m_loading.cancel();
        if (const std::optional<QByteArray> contents = m_repository->readWorkingFile(file.path, sizeLimit)) {
            showContents(*contents);
        } else {
            m_loadingBlame.cancel();
            m_progress->hide();
            m_blame.reset();
            m_viewer->showNotice(i18n("The working directory has no regular file “%1” that can be shown.", pathText(file.path)));
            Q_EMIT stateChanged();
        }
        return;
    }
    const auto show = [this](const std::expected<std::optional<QByteArray>, GitError> &result) {
        if (!result) {
            readFailed(result.error());
        } else if (!*result) {
            m_viewer->showNotice(i18n("This file is too large to be shown."));
        } else {
            showContents(**result);
        }
    };
    const FileRevision wanted{.commit = file.revision.commit, .path = file.path};
    m_loading = m_repository->loadTreeFile(wanted, [this, show, path = file.path](const std::expected<std::optional<TreeFile>, GitError> &result) {
        if (!result) {
            readFailed(result.error());
        } else if (!*result) {
            m_viewer->showNotice(i18n("This commit deleted “%1”.", pathText(path)));
        } else if ((*result)->kind == TreeFile::Kind::File) {
            m_loading = m_repository->loadBlob((*result)->id, sizeLimit, show);
        } else {
            m_viewer->showNotice((*result)->kind == TreeFile::Kind::Submodule ? i18n("This is a submodule, which has no lines.")
                                                                              : i18n("This is a symbolic link, which has no lines."));
        }
    });
}

void BlameView::showContents(const QByteArray &contents)
{
    if (!m_viewer->showsText() || contents != m_contents) {
        m_contents = contents;
        m_blame.reset();
        m_viewer->showFile(m_place.file.path, contents);
        m_viewer->textView()->goToLine(m_place.line);
    }
    readBlame();
}

void BlameView::readBlame()
{
    if (!m_viewer->showsText()) {
        // There is nothing to blame, or the user has to ask for it first.
        m_loadingBlame.cancel();
        m_progress->hide();
        Q_EMIT stateChanged();
        return;
    }
    m_progress->show();
    m_loadingBlame = m_repository->loadBlame(m_place.file, m_options, [this](const std::expected<Blame, GitError> &result) {
        m_progress->hide();
        if (result) {
            showBlame(*result);
        } else {
            m_viewer->textView()->setNotes({});
            m_blame.reset();
            readFailed(result.error());
        }
    });
}

void BlameView::showBlame(const Blame &blame)
{
    if (m_place.file.revision.isUncommitted() && comparable(blame.contents) != comparable(m_contents)) {
        // The file was changed in between.
        m_place.line = currentLine();
        m_contents = blame.contents;
        m_viewer->showFile(m_place.file.path, m_contents, true);
        m_viewer->textView()->goToLine(m_place.line);
    }
    m_blame = blame;

    QList<LineNote> notes;
    QHash<QString, LineNote> known;
    QString previous;
    for (int line = 0; line < blame.lines.size(); ++line) {
        const QString &commit = blame.origins[blame.lines[line].origin].commit;
        if (notes.isEmpty() || commit != previous) {
            if (!known.contains(commit)) {
                known.insert(commit, noteFor(blame, commit));
            }
            notes.append(known[commit]);
            notes.last().line = line;
            previous = commit;
        }
        ++notes.last().lineCount;
    }
    m_viewer->textView()->setNotes(notes);
    Q_EMIT stateChanged();
}

void BlameView::readFailed(const GitError &error)
{
    m_isIncomplete = true;
    Q_EMIT stateChanged();
    Q_EMIT loadFailed(error);
}

void BlameView::updateTitle()
{
    QString title;
    if (m_wanted) {
        const QString path = pathText(m_place.file.path);
        title = m_place.file.revision.isUncommitted() ? i18nc("a file", "%1 in the working directory", path)
                                                      : i18nc("a file and a commit id", "%1 at commit %2", path, m_place.file.revision.commit.first(10));
    }
    m_title->setText(title);
    m_title->setToolTip(title.toHtmlEscaped());
}

const BlameOptions &BlameView::options() const
{
    return m_options;
}

void BlameView::setOptions(const BlameOptions &options)
{
    if (std::exchange(m_options, options) == options || !m_wanted || !m_viewer->showsText()) {
        return;
    }
    m_blame.reset();
    m_viewer->textView()->setNotes({});
    m_isIncomplete = false;
    readBlame();
    Q_EMIT stateChanged();
}

int BlameView::currentLine() const
{
    return m_viewer->textView()->textCursor().blockNumber() + 1;
}

const Blame::Origin *BlameView::currentOrigin() const
{
    const int line = currentLine() - 1;
    return m_blame && m_viewer->showsText() && line < m_blame->lines.size() ? &m_blame->origins[m_blame->lines[line].origin] : nullptr;
}

QString BlameView::currentCommit() const
{
    const Blame::Origin *origin = currentOrigin();
    return origin ? origin->commit : QString();
}

bool BlameView::hasPrevious() const
{
    const Blame::Origin *origin = currentOrigin();
    return origin && origin->previous;
}

void BlameView::showPrevious()
{
    const int line = currentLine();
    const Blame::Origin origin = *currentOrigin();
    m_findingLine = m_repository->loadPreviousLine(origin, m_blame->lines[line - 1].number, [this, line, previous = *origin.previous](const std::expected<int, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_place.line = line;
        m_back.append(m_place);
        goTo({.file = {.revision = previous.commit, .path = previous.path}, .line = *result});
    });
}

bool BlameView::canGoBack() const
{
    return !m_back.isEmpty();
}

void BlameView::goBack()
{
    goTo(m_back.takeLast());
}

FileViewer *BlameView::viewer() const
{
    return m_viewer;
}

QToolBar *BlameView::toolBar() const
{
    return m_toolBar;
}
