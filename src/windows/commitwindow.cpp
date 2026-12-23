#include "windows/commitwindow.h"

#include "app/commandregistry.h"
#include "views/diffpanel.h"
#include "views/filelist.h"
#include "views/fileviewer.h"
#include "views/pathtext.h"
#include "views/textview.h"
#include "windows/actionrunner.h"
#include "windows/filetools.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

CommitWindow::CommitWindow(MainWindow *mainWindow)
    : SecondaryWindow(mainWindow)
    , m_unstaged(new FileList)
    , m_staged(new FileList)
    , m_shownList(m_unstaged)
    , m_diffTitle(new QLabel)
    , m_diff(new DiffPanel)
    , m_tools(new FileTools(this,
                            {
                                .commands = commands(),
                                .panel = m_unstaged,
                                .repository = [this] { return repository(); },
                                .selected =
                                    [this] {
                                        const auto change = m_diff->selectedChange();
                                        return change ? FileTools::Selection(change->first, change->second) : FileTools::Selection();
                                    },
                                .showError = [this](const QString &message, const GitError &error) { showError(message, error); },
                            }))
    , m_message(new QPlainTextEdit)
    , m_hint(new QLabel)
    , m_detachedWarning(new KMessageWidget)
    , m_mainSplitter(new QSplitter(Qt::Horizontal))
    , m_listSplitter(new QSplitter(Qt::Vertical))
    , m_messageSplitter(new QSplitter(Qt::Vertical))
{
    setObjectName(QStringLiteral("commitWindow"));
    showHead();

    addCommands();
    m_tools->addPanel(m_staged);
    m_tools->addViewer(m_diff->viewer());
    addFileCommands();
    viewerCommands()->addViewer(m_diff->viewer());
    setContents(createContents());
    resize(1000, 700);
    restoreLayout();
    setAutoSaveSettings(QStringLiteral("CommitWindow"));

    for (FileList *list : {m_unstaged, m_staged}) {
        connect(list, &FileList::selectedFileChanged, this, [this, list] {
            showSelectedFile(list);
        });
        connect(list, &FileList::selectionChanged, commands(), &CommandRegistry::updateAvailability);
    }
    // Both lists keep their selection, so entering one has to show its file again.
    connect(qApp, &QApplication::focusChanged, this, [this](const QWidget *, const QWidget *now) {
        for (FileList *list : {m_unstaged, m_staged}) {
            if (list != m_shownList && list->isAncestorOf(now) && list->selectedFile()) {
                showSelectedFile(list);
            }
        }
    });
    connect(m_diff, &DiffPanel::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The changes could not be read."), error);
    });
    connect(mainWindow, &MainWindow::refreshed, this, &CommitWindow::reload);
    connect(m_message, &QPlainTextEdit::textChanged, this, &CommitWindow::updateCommitState);
    loadTemplate();
    m_unstaged->setFocus();
}

CommitWindow::~CommitWindow()
{
    disconnect(qApp, nullptr, this, nullptr); // The focus still moves while the parts are deleted.
    KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    settings.writeEntry("CommitMainSplitter", m_mainSplitter->saveState());
    settings.writeEntry("CommitListSplitter", m_listSplitter->saveState());
    settings.writeEntry("CommitMessageSplitter", m_messageSplitter->saveState());
}

QWidget *CommitWindow::createContents()
{
    m_unstaged->setObjectName(QStringLiteral("unstagedFiles"));
    m_unstaged->setListName(i18n("Unstaged files"));
    m_unstaged->setMultipleSelection(true);
    m_staged->setObjectName(QStringLiteral("stagedFiles"));
    m_staged->setListName(i18n("Staged files"));
    m_staged->setMultipleSelection(true);

    m_diffTitle->setObjectName(QStringLiteral("diffTitle"));
    m_diffTitle->setTextFormat(Qt::PlainText);
    m_diffTitle->setMargin(4);
    m_diffTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    m_message->setObjectName(QStringLiteral("commitMessage"));
    m_message->setAccessibleName(i18n("Commit message"));
    m_message->setPlaceholderText(i18n("Commit message"));
    m_message->setTabChangesFocus(true);
    m_message->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    m_hint->setObjectName(QStringLiteral("commitHint"));
    m_hint->setTextFormat(Qt::PlainText);
    m_hint->setWordWrap(true);

    m_detachedWarning->setObjectName(QStringLiteral("detachedWarning"));
    m_detachedWarning->setMessageType(KMessageWidget::Warning);
    m_detachedWarning->setTextFormat(Qt::PlainText);
    m_detachedWarning->setWordWrap(true);
    m_detachedWarning->setCloseButtonVisible(false);

    m_listSplitter->setChildrenCollapsible(false);
    const auto addArea = [this](QWidget *first, QWidget *second) {
        auto *area = new QWidget;
        auto *layout = new QVBoxLayout(area);
        layout->setContentsMargins({});
        layout->setSpacing(0);
        layout->addWidget(first);
        layout->addWidget(second);
        m_listSplitter->addWidget(area);
    };
    addArea(m_unstaged, createButtons({QStringLiteral("commitWindow.stage"), QStringLiteral("commitWindow.stageAll")}));
    addArea(createButtons({QStringLiteral("commitWindow.unstage"), QStringLiteral("commitWindow.unstageAll")}), m_staged);

    auto *diffArea = new QWidget;
    auto *diffLayout = new QVBoxLayout(diffArea);
    diffLayout->setContentsMargins({});
    diffLayout->setSpacing(0);
    diffLayout->addWidget(m_diffTitle);
    diffLayout->addWidget(m_diff, 1);

    m_messageSplitter->setChildrenCollapsible(false);
    m_messageSplitter->addWidget(diffArea);
    auto *messageArea = new QWidget;
    auto *messageLayout = new QVBoxLayout(messageArea);
    messageLayout->setContentsMargins({});
    messageLayout->setSpacing(0);
    messageLayout->addWidget(m_detachedWarning);
    messageLayout->addWidget(m_message, 1);
    auto *commitRow = new QHBoxLayout;
    commitRow->addWidget(createButtons({QStringLiteral("commitWindow.commit")}));
    commitRow->addWidget(m_hint, 1);
    messageLayout->addLayout(commitRow);
    m_messageSplitter->addWidget(messageArea);
    m_messageSplitter->setStretchFactor(0, 1);

    m_mainSplitter->setChildrenCollapsible(false);
    m_mainSplitter->addWidget(m_listSplitter);
    m_mainSplitter->addWidget(m_messageSplitter);
    m_mainSplitter->setStretchFactor(1, 1);
    return m_mainSplitter;
}

QWidget *CommitWindow::createButtons(const QStringList &commandIds)
{
    auto *row = new QWidget;
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(4, 4, 4, 4);
    for (const QString &id : commandIds) {
        auto *button = new QToolButton;
        button->setObjectName(id.section(QLatin1Char('.'), 1));
        button->setDefaultAction(commands()->action(id));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setFocusPolicy(Qt::TabFocus);
        layout->addWidget(button);
    }
    layout->addStretch();
    return row;
}

void CommitWindow::restoreLayout()
{
    const KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    const auto restore = [&settings](QSplitter *splitter, const char *key, const QList<int> &defaults) {
        splitter->setSizes(defaults);
        splitter->restoreState(settings.readEntry(key, QByteArray()));
    };
    restore(m_mainSplitter, "CommitMainSplitter", {330, 670});
    restore(m_listSplitter, "CommitListSplitter", {350, 350});
    restore(m_messageSplitter, "CommitMessageSplitter", {500, 200});
}

void CommitWindow::addCommands()
{
    const auto addFocusCommand = [this](const QString &id, const QString &text, Qt::Key key, const std::function<QWidget *()> &target) {
        commands()->add({
            .id = id,
            .text = text,
            .icon = {},
            .shortcuts = {Qt::CTRL | key},
            .run = [target] { target()->setFocus(Qt::ShortcutFocusReason); },
            .isAvailable = {},
        });
    };
    addFocusCommand(QStringLiteral("commitWindow.goToUnstaged"), i18nc("@action", "Go to Unstaged Files"), Qt::Key_1, [this] {
        return m_unstaged;
    });
    addFocusCommand(QStringLiteral("commitWindow.goToDiff"), i18nc("@action", "Go to Diff"), Qt::Key_2, [this]() -> QWidget * {
        TextView *text = m_diff->viewer()->textView();
        return text->isVisible() ? static_cast<QWidget *>(text) : m_diff->viewer();
    });
    addFocusCommand(QStringLiteral("commitWindow.goToStaged"), i18nc("@action", "Go to Staged Files"), Qt::Key_3, [this] {
        return m_staged;
    });
    addFocusCommand(QStringLiteral("commitWindow.goToMessage"), i18nc("@action", "Go to Message"), Qt::Key_4, [this] {
        return m_message;
    });
}

void CommitWindow::addFileCommands()
{
    commands()->add({
        .id = QStringLiteral("commitWindow.stage"),
        .text = i18nc("@action", "&Stage"),
        .icon = QStringLiteral("vcs-added"),
        .shortcuts = {Qt::Key_S},
        .panel = m_unstaged,
        .changesRepository = true,
        .run = [this] { stage(m_unstaged->selectedFiles()); },
        .isAvailable = [this] { return !m_unstaged->selectedFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.stageAll"),
        .text = i18nc("@action", "Stage &All"),
        .icon = {},
        .shortcuts = {Qt::CTRL | Qt::Key_S},
        .changesRepository = true,
        .run = [this] { stage(stageableFiles()); },
        .isAvailable = [this] { return !stageableFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.unstage"),
        .text = i18nc("@action", "&Unstage"),
        .icon = QStringLiteral("vcs-removed"),
        .shortcuts = {Qt::Key_U},
        .panel = m_staged,
        .changesRepository = true,
        .run = [this] { unstage(m_staged->selectedFiles()); },
        .isAvailable = [this] { return !m_staged->selectedFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.unstageAll"),
        .text = i18nc("@action", "U&nstage All"),
        .icon = {},
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { unstage(m_staged->shownFiles()); },
        .isAvailable = [this] { return !m_staged->shownFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.ignore"),
        .text = i18nc("@action", "Add to .&gitignore"),
        .icon = {},
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { ignoreSelected(); },
        .isAvailable =
            [this] {
                const QList<ChangedFile> files = m_unstaged->selectedFiles();
                return !files.isEmpty() && std::ranges::all_of(files, [](const ChangedFile &file) {
                    return file.status == ChangedFile::Status::Untracked;
                });
            },
    });

    commands()->add({
        .id = QStringLiteral("commitWindow.commit"),
        .text = i18nc("@action", "&Commit"),
        .icon = QStringLiteral("vcs-commit"),
        .shortcuts = {Qt::CTRL | Qt::Key_Return, Qt::CTRL | Qt::Key_Enter},
        .changesRepository = true,
        .run = [this] { commit(); },
        .isAvailable = [this] { return m_status && commitProblem().isEmpty(); },
    });

    const auto addStep = [this](const QString &id, const QString &text, Qt::Key key, int step) {
        commands()->add({
            .id = id,
            .text = text,
            .icon = {},
            .shortcuts = {Qt::CTRL | key},
            .run = [this, step] { m_shownList->selectNeighbour(step); },
            .isAvailable = {},
        });
    };
    addStep(QStringLiteral("commitWindow.nextFile"), i18nc("@action", "Next File"), Qt::Key_N, 1);
    addStep(QStringLiteral("commitWindow.previousFile"), i18nc("@action", "Previous File"), Qt::Key_P, -1);
    commands()->add({
        .id = QStringLiteral("commitWindow.refresh"),
        .text = i18nc("@action", "&Refresh"),
        .icon = QStringLiteral("view-refresh"),
        .shortcuts = {Qt::Key_F5},
        .run = [this] { mainWindow()->refresh(); },
        .isAvailable = {},
    });

    const auto addMenu = [this](FileList *list, const QString &name, const QStringList &commandIds) {
        auto *menu = new QMenu(this);
        menu->setObjectName(name);
        for (const QString &id : commandIds) {
            menu->addAction(commands()->action(id));
        }
        menu->addSeparator();
        for (const QString &id : FileTools::commandIds()) {
            menu->addAction(commands()->action(id));
        }
        connect(list, &FileList::contextMenuRequested, menu, [menu](const QPoint &position) {
            menu->popup(position);
        });
    };
    addMenu(m_unstaged, QStringLiteral("unstagedMenu"), {QStringLiteral("commitWindow.stage"), QStringLiteral("commitWindow.ignore")});
    addMenu(m_staged, QStringLiteral("stagedMenu"), {QStringLiteral("commitWindow.unstage")});
}

QList<ChangedFile> CommitWindow::stageableFiles() const
{
    QList<ChangedFile> files = m_unstaged->shownFiles();
    files.removeIf([](const ChangedFile &file) {
        return file.status == ChangedFile::Status::Conflicted;
    });
    return files;
}

void CommitWindow::stage(const QList<ChangedFile> &files)
{
    m_unstaged->preferNextFile();
    mainWindow()->actions()->run(
        i18n("The files could not be staged."),
        [files](const Repository &repository, const auto &done) {
            repository.stage(files, done);
        },
        this);
}

void CommitWindow::unstage(const QList<ChangedFile> &files)
{
    m_staged->preferNextFile();
    mainWindow()->actions()->run(
        i18n("The files could not be unstaged."),
        [files](const Repository &repository, const auto &done) {
            repository.unstage(files, done);
        },
        this);
}

void CommitWindow::ignoreSelected()
{
    m_unstaged->preferNextFile();
    mainWindow()->actions()->run(
        i18n("The files could not be ignored."),
        [files = m_unstaged->selectedFiles()](const Repository &repository, const auto &done) {
            repository.ignore(files, done);
        },
        this);
}

void CommitWindow::loadTemplate()
{
    m_loadingTemplate = repository()->loadCommitTemplate([this](const std::expected<CommitTemplate, GitError> &result) {
        if (!result) {
            showError(i18n("The template for commit messages could not be read."), result.error());
            return;
        }
        m_template = *result;
        if (m_message->document()->isEmpty()) {
            m_message->setPlainText(m_template.text);
        }
        updateCommitState();
    });
}

namespace
{
/// The text without the template's advice. Other lines that look like comments stay, such as "#12 is fixed".
QString withoutAdvice(const QString &text, const QStringList &advice)
{
    if (advice.isEmpty()) {
        return text;
    }
    QStringList lines = text.split(QLatin1Char('\n'));
    lines.removeIf([&advice](const QString &line) {
        return advice.contains(line);
    });
    return lines.join(QLatin1Char('\n'));
}
}

QString CommitWindow::message() const
{
    return withoutAdvice(m_message->toPlainText(), m_template.advice);
}

QString CommitWindow::commitProblem() const
{
    if (!m_status) {
        return {};
    }
    if (std::ranges::contains(m_status->unstaged, ChangedFile::Status::Conflicted, &ChangedFile::status)) {
        return i18n("Resolve the conflicts and stage those files first.");
    }
    // A merge needs a commit even if it changes nothing.
    if (m_status->staged.isEmpty() && !m_isMerging) {
        return i18n("Nothing is staged.");
    }
    const QString text = message().trimmed();
    if (text.isEmpty()) {
        return i18n("Enter a commit message.");
    }
    if (text == withoutAdvice(m_template.text, m_template.advice).trimmed()) {
        return i18n("Edit the commit message. It is still the template.");
    }
    return {};
}

void CommitWindow::updateCommitState()
{
    m_hint->setText(m_isCommitting ? i18n("Committing…") : commitProblem());
    commands()->updateAvailability();
}

void CommitWindow::commit()
{
    m_isCommitting = true;
    m_message->setReadOnly(true);
    hideMessage();
    updateCommitState();
    mainWindow()->actions()->run(
        i18n("The commit could not be created. The message and the staged files are kept."),
        [self = QPointer(this), text = message()](const Repository &repository, const auto &done) {
            repository.commit(text, [self, done](const std::expected<void, GitError> &result) {
                if (self) {
                    self->m_isCommitting = false;
                    self->m_message->setReadOnly(false);
                    self->hideMessage();
                    self->updateCommitState();
                    if (result) {
                        self->close();
                    }
                }
                done(result);
            });
        },
        this);
}

bool CommitWindow::queryClose()
{
    // If the commit fails, the message is still needed. Once the repository is closed, though, there is no way to use it.
    if (!m_isCommitting || mainWindow()->repository() != repository()) {
        return true;
    }
    showMessage(i18n("Git is still creating the commit. The window will close when it has finished."));
    return false;
}

void CommitWindow::reload()
{
    showHead();
    m_loadingFiles = repository()->loadIsMerging([this](const std::expected<bool, GitError> &merging) {
        m_isMerging = merging.value_or(false);
        m_loadingFiles = repository()->loadStatus([this](const std::expected<WorkingTreeStatus, GitError> &status) {
            if (status) {
                showStatus(*status);
            } else {
                showError(i18n("The uncommitted changes could not be read."), status.error());
            }
        });
    });
}

void CommitWindow::showHead()
{
    const Head &head = mainWindow()->head();
    const QString repositoryName = repository()->name();
    if (!head.isDetached()) {
        setCaption(i18nc("@title:window branch, repository", "Commit to %1 (%2)", head.branch, repositoryName));
    } else if (!head.commit.isEmpty()) {
        setCaption(i18nc("@title:window commit, repository", "Commit to detached HEAD at %1 (%2)", head.shortCommit, repositoryName));
        m_detachedWarning->setText(
            i18n("HEAD is detached at %1, so the commit will not be on any branch and is easy to lose. To keep it, create a branch first.", head.shortCommit));
    } else {
        setCaption(i18nc("@title:window repository", "Commit (%1)", repositoryName)); // HEAD hasn't been read yet.
    }
    m_detachedWarning->setVisible(head.isDetached() && !head.commit.isEmpty());
}

void CommitWindow::showStatus(const WorkingTreeStatus &status)
{
    m_status = status;
    // Each list shows its file when it is filled, so the one whose file should stay comes last.
    const bool stagedLast = m_shownList == m_staged ? !status.staged.isEmpty() : status.unstaged.isEmpty();
    const auto fill = [&status, this](bool staged) {
        if (staged) {
            m_staged->setGroups({{i18nc("@title:group", "Staged (%1)", status.staged.size()), status.staged}});
        } else {
            m_unstaged->setGroups({{i18nc("@title:group", "Unstaged (%1)", status.unstaged.size()), status.unstaged}});
        }
    };
    fill(!stagedLast);
    fill(stagedLast);
    updateCommitState();
}

void CommitWindow::showSelectedFile(FileList *list)
{
    m_shownList = list;
    const std::optional<FileList::Entry> selected = list->selectedFile();
    if (!selected) {
        m_diffTitle->clear();
        m_diff->clear();
        commands()->updateAvailability();
        return;
    }
    const QString name = pathText(selected->file.path);
    if (list == m_staged) {
        m_diffTitle->setText(i18nc("@title:group file", "Staged: %1", name));
        m_diff->showFile(repository(), {.from = mainWindow()->head().commit, .to = Revision::Kind::Index}, selected->file);
    } else {
        m_diffTitle->setText(i18nc("@title:group file", "Unstaged: %1", name));
        m_diff->showFile(repository(), {.from = Revision::Kind::Index, .to = Revision::Kind::WorkingDirectory}, selected->file);
    }
    commands()->updateAvailability();
}
