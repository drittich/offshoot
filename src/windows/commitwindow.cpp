#include "windows/commitwindow.h"

#include "app/commandregistry.h"
#include "app/messagedrafts.h"
#include "features/push.h"
#include "repository/pathtext.h"
#include "views/diffpanel.h"
#include "views/filelist.h"
#include "views/fileviewer.h"
#include "views/fixedfont.h"
#include "views/operationnotice.h"
#include "views/refstree.h"
#include "views/textview.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/filetools.h"
#include "windows/mainwindow.h"
#include "windows/messageeditor.h"
#include "windows/stagingcommands.h"
#include "windows/viewercommands.h"
#include "windows/windowsizes.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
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
                                .selected = [this] { return FileTools::Selection(m_diff); },
                                .showError = [this](const QString &message, const GitError &error) { showError(message, error); },
                            }))
    , m_staging(new StagingCommands({
          .mainWindow = mainWindow,
          .window = this,
          .commands = commands(),
          .unstaged = m_unstaged,
          .staged = m_staged,
          .diff = m_diff,
      }))
    , m_message(new MessageEditor(repository()->root()))
    , m_amend(new QCheckBox(i18nc("@option:check", "A&mend last commit")))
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
    resizeToText(this, 125, 38);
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
    // Whether there is a remote to push to.
    connect(mainWindow->refsTree(), &RefsTree::loaded, commands(), &CommandRegistry::updateAvailability);
    connect(m_message, &QPlainTextEdit::textChanged, this, &CommitWindow::updateCommitState);
    connect(m_amend, &QCheckBox::toggled, this, &CommitWindow::reload);
    connect(m_amend, &QCheckBox::clicked, this, [this] {
        m_isSwitchingAmend = true;
    });
    connect(mainWindow->operationNotice(), &OperationNotice::operationChanged, this, &CommitWindow::updateCommitState);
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
    useFixedFont(m_message);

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
    addArea(m_unstaged, createButtons({QStringLiteral("staging.stage"), QStringLiteral("commitWindow.stageAll")}));
    addArea(createButtons({QStringLiteral("staging.unstage"), QStringLiteral("commitWindow.unstageAll")}), m_staged);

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
    commitRow->addWidget(createButtons(
        {QStringLiteral("commitWindow.commit"), QStringLiteral("commitWindow.commitAndPush"), QStringLiteral("commitWindow.recentMessages")}));
    m_amend->setObjectName(QStringLiteral("amend"));
    m_amend->setToolTip(i18nc("@info:tooltip", "Replaces the last commit by one with this message, which also contains what is staged"));
    commitRow->addWidget(m_amend);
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
    restore(m_mainSplitter, "CommitMainSplitter", {textWidth(this, 41), textWidth(this, 84)});
    restore(m_listSplitter, "CommitListSplitter", {textHeight(this, 19), textHeight(this, 19)});
    restore(m_messageSplitter, "CommitMessageSplitter", {textHeight(this, 27), textHeight(this, 11)});
}

void CommitWindow::addCommands()
{
    const auto addFocusCommand = [this](const QString &id, const std::function<QWidget *()> &target) {
        commands()->add({
            .id = id,
            .icon = {},
            .run = [target] { target()->setFocus(Qt::ShortcutFocusReason); },
            .isAvailable = {},
        });
    };
    addFocusCommand(QStringLiteral("commitWindow.goToUnstaged"), [this] {
        return m_unstaged;
    });
    addFocusCommand(QStringLiteral("commitWindow.goToDiff"), [this]() -> QWidget * {
        TextView *text = m_diff->viewer()->textView();
        return text->isVisible() ? static_cast<QWidget *>(text) : m_diff->viewer();
    });
    addFocusCommand(QStringLiteral("commitWindow.goToStaged"), [this] {
        return m_staged;
    });
    addFocusCommand(QStringLiteral("commitWindow.goToMessage"), [this] {
        return m_message;
    });
}

void CommitWindow::addFileCommands()
{
    commands()->add({
        .id = QStringLiteral("commitWindow.stageAll"),
        .icon = {},
        .changesRepository = true,
        .run = [this] { m_staging->stage(stageableFiles()); },
        .isAvailable = [this] { return !stageableFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.unstageAll"),
        .icon = {},
        .changesRepository = true,
        .run = [this] { m_staging->unstage(m_staged->shownFiles()); },
        .isAvailable = [this] { return !m_staged->shownFiles().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.ignore"),
        .icon = {},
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
        .icon = QStringLiteral("vcs-commit"),
        .changesRepository = true,
        .run = [this] { commit(false); },
        .isAvailable = [this] { return m_status && isMessageCurrent() && commitProblem().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.commitAndPush"),
        .icon = QStringLiteral("vcs-push"),
        .changesRepository = true,
        .run = [this] { commit(true); },
        .isAvailable = [this] { return m_status && isMessageCurrent() && commitProblem().isEmpty() && canPush(); },
    });
    commands()->add({
        .id = QStringLiteral("commitWindow.recentMessages"),
        .icon = QStringLiteral("document-open-recent"),
        .run = [this] { showRecentMessages(); },
        .isAvailable = [this] { return !m_isCommitting; },
    });

    const auto addStep = [this](const QString &id, int step) {
        commands()->add({
            .id = id,
            .icon = {},
            .run = [this, step] { m_shownList->selectNeighbour(step); },
            .isAvailable = {},
        });
    };
    addStep(QStringLiteral("commitWindow.nextFile"), 1);
    addStep(QStringLiteral("commitWindow.previousFile"), -1);
    commands()->add({
        .id = QStringLiteral("commitWindow.refresh"),
        .icon = QStringLiteral("view-refresh"),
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
    addMenu(m_unstaged, QStringLiteral("unstagedMenu"), StagingCommands::unstagedFileCommandIds() << QStringLiteral("commitWindow.ignore"));
    addMenu(m_staged, QStringLiteral("stagedMenu"), StagingCommands::stagedFileCommandIds());
}

QList<ChangedFile> CommitWindow::stageableFiles() const
{
    QList<ChangedFile> files = m_unstaged->shownFiles();
    files.removeIf([](const ChangedFile &file) {
        return file.status == ChangedFile::Status::Conflicted;
    });
    return files;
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

void CommitWindow::loadMessage(const std::function<void()> &done)
{
    // A commit that is being made has its message already. If it fails, everything is read again.
    if (m_isCommitting) {
        done();
        return;
    }
    const auto finish = [this, done](bool putAway) {
        // When the user switches Amend, it is plain where the message went.
        if (putAway && !m_isSwitchingAmend) {
            showMessage(i18n("This commit starts with another message. The one you were writing is kept under Recent Messages."));
        }
        m_isSwitchingAmend = false;
        done();
    };
    if (m_amend->isChecked()) {
        const QString commit = mainWindow()->head().commit;
        m_loadingMessage = repository()->loadCommitDetails(commit, [this, commit, done, finish](const std::expected<CommitDetails, GitError> &details) {
            if (details) {
                finish(m_message->writeAmended(commit, details->message));
            } else {
                showError(i18n("The message of the last commit could not be read."), details.error());
                done();
            }
        });
        return;
    }
    m_loadingMessage = repository()->loadStartingMessage([this, finish](const std::expected<StartingMessage, GitError> &start) {
        const QString error = start ? QString() : start.error().output;
        if (!start && error != m_messageError) {
            showError(i18n("The template for commit messages could not be read."), start.error());
        }
        m_messageError = error;
        finish(m_message->writeNew(start.value_or(StartingMessage{})));
    });
}

void CommitWindow::showRecentMessages()
{
    const auto show = [this](const QStringList &messages) {
        if (isHidden() || m_isCommitting) {
            return;
        }
        auto *menu = new QMenu(this);
        menu->setObjectName(QStringLiteral("recentMessagesMenu"));
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->setToolTipsVisible(true);
        if (const QList<MessageDraft> drafts = m_message->otherDrafts(); !drafts.isEmpty()) {
            menu->addSection(i18nc("@title:menu commit messages", "Unfinished"));
            for (const MessageDraft &draft : drafts) {
                addRecentMessage(menu, draft.text);
            }
            menu->addSection(i18nc("@title:menu commit messages", "Recent Commits"));
        }
        for (const QString &message : messages) {
            addRecentMessage(menu, message);
        }
        if (menu->isEmpty()) {
            menu->addAction(i18nc("@item:inmenu", "No Messages Yet"))->setEnabled(false);
        }
        const auto *button = findChild<QToolButton *>(QStringLiteral("recentMessages"));
        menu->popup(button->mapToGlobal(QPoint(0, button->height())));
    };
    const QString head = mainWindow()->head().commit;
    if (head.isEmpty()) {
        show({});
        return;
    }
    m_loadingRecentMessages = repository()->loadRecentMessages(head, [this, show](const std::expected<QStringList, GitError> &messages) {
        if (!messages) {
            showError(i18n("The recent messages could not be read."), messages.error());
        }
        show(messages.value_or(QStringList()));
    });
}

void CommitWindow::addRecentMessage(QMenu *menu, const QString &text)
{
    constexpr qsizetype maximumCharacters = 80;
    const QString trimmed = text.trimmed();
    QString title = trimmed.section(QLatin1Char('\n'), 0, 0);
    if (title.size() > maximumCharacters) {
        title = title.first(maximumCharacters) + QStringLiteral("…");
    }
    QAction *action = menu->addAction(title.replace(QLatin1Char('&'), QLatin1String("&&")), this, [this, text] {
        m_message->replaceText(text);
        m_message->setFocus();
    });
    constexpr qsizetype maximumToolTip = 2000;
    // As rich text, because a tool tip guesses from the text which of the two it is.
    action->setToolTip(QStringLiteral("<p style='white-space:pre-wrap'>%1</p>").arg(trimmed.first(qMin(maximumToolTip, trimmed.size())).toHtmlEscaped()));
}

bool CommitWindow::isAmending() const
{
    return !m_message->amendedCommit().isEmpty();
}

bool CommitWindow::canAmend() const
{
    // Git refuses during a merge or cherry-pick. During a rebase, the last commit may not be the one the user is working on.
    return !mainWindow()->head().commit.isEmpty() && mainWindow()->operationNotice()->operation().kind == Operation::Kind::None;
}

bool CommitWindow::isMessageCurrent() const
{
    return m_message->amendedCommit() == (m_amend->isChecked() ? mainWindow()->head().commit : QString());
}

QString CommitWindow::commitProblem() const
{
    if (!m_status) {
        return {};
    }
    if (std::ranges::contains(m_status->unstaged, ChangedFile::Status::Conflicted, &ChangedFile::status)) {
        return i18n("Resolve the conflicts and stage those files first.");
    }
    if (isAmending() && m_status->staged.isEmpty() && !m_message->isEdited()) {
        return i18n("Change the message or stage something to amend the commit.");
    }
    // A merge needs a commit even if it changes nothing.
    if (m_status->staged.isEmpty() && !m_isMerging && !isAmending()) {
        return i18n("Nothing is staged.");
    }
    if (m_message->message().trimmed().isEmpty()) {
        return i18n("Enter a commit message.");
    }
    if (m_message->isStillTemplate()) {
        return i18n("Edit the commit message. It is still the template.");
    }
    return {};
}

void CommitWindow::updateCommitState()
{
    if (!canAmend()) {
        m_amend->setChecked(false);
    }
    m_amend->setEnabled(canAmend() && !m_isCommitting);
    commands()->action(QStringLiteral("commitWindow.commit"))->setText(isAmending() ? i18nc("@action", "Amend &Commit") : i18nc("@action", "&Commit"));
    commands()->action(QStringLiteral("commitWindow.commitAndPush"))
        ->setText(isAmending() ? i18nc("@action", "Amend && &Push") : i18nc("@action", "Commit && &Push"));
    m_hint->setText(m_isCommitting ? i18n("Committing…") : commitProblem());
    commands()->updateAvailability();
}

bool CommitWindow::canPush() const
{
    return !mainWindow()->head().isDetached() && !mainWindow()->refsTree()->refs().remotes.isEmpty();
}

void CommitWindow::commit(bool thenPush)
{
    const Head head = mainWindow()->head();
    if (!isAmending()) {
        runCommit(thenPush, head);
        return;
    }
    const QString commit = m_message->amendedCommit();
    const auto amend = [self = QPointer(this), commit, thenPush, head] {
        // Something else may have happened while the user was asked.
        if (self && !self->isHidden() && self->m_message->amendedCommit() == commit) {
            self->runCommit(thenPush, head);
        }
    };
    mainWindow()->actions()->prepare<QStringList>(
        i18n("The commit could not be amended."),
        [commit](const Repository &repository, const auto &done) {
            return repository.loadRemoteBranchesWith(commit, done);
        },
        [self = QPointer(this), window = mainWindow(), amend](const QStringList &branches) {
            if (branches.isEmpty() || !self) {
                amend();
                return;
            }
            confirmAction(window,
                          {
                              .question = i18n("Amend a commit that is already on a remote?"),
                              .consequences = i18n("Others may already have the commit. Amending replaces it only here, so you would have to force push, and "
                                                   "they would have to repair their branches. It is on:"),
                              .items = branches,
                              .button = i18nc("@action:button", "Amend"),
                              .icon = QStringLiteral("vcs-commit"),
                          },
                          amend,
                          self);
        });
}

void CommitWindow::runCommit(bool thenPush, const Head &head)
{
    m_message->keepDraft();
    m_isCommitting = true;
    m_message->setReadOnly(true);
    hideMessage();
    updateCommitState();
    const BeforePush before = isAmending() ? BeforePush::Amended : BeforePush::Committed;
    mainWindow()->actions()->runWithResult<bool>(
        isAmending() ? i18n("The commit could not be amended. The message and the staged files are kept.")
                     : i18n("The commit could not be created. The message and the staged files are kept."),
        [self = QPointer(this), draft = m_message->toPlainText(), text = m_message->message(), isAmend = isAmending(), head](
            const Repository &repository,
            const auto &done) {
            const auto finished = [self, done, draft, root = repository.root()](const std::expected<void, GitError> &result) {
                // The window may be gone, if another repository was opened. The draft is there until the commit is.
                if (result) {
                    MessageDrafts::removeText(root, draft);
                }
                if (self) {
                    self->m_isCommitting = false;
                    self->m_message->setReadOnly(false);
                    self->hideMessage();
                    self->updateCommitState();
                    if (result) {
                        self->close();
                    }
                }
                if (result) {
                    done(true);
                } else {
                    done(std::unexpected(result.error()));
                }
            };
            if (isAmend) {
                repository.amend(text, head, finished);
            } else {
                repository.commit(text, head, finished);
            }
        },
        [window = mainWindow(), thenPush, before](bool) {
            if (thenPush) {
                quickPush(window, before);
            }
        },
        this);
    if (thenPush) {
        mainWindow()->actions()->expectNext();
    }
}

bool CommitWindow::queryClose()
{
    m_message->keepDraft();
    // If the commit fails, the window is still needed. Once the repository is closed, though, only the draft is of use.
    if (!m_isCommitting || mainWindow()->repository() != repository()) {
        return true;
    }
    showMessage(i18n("Git is still creating the commit. The window will close when it has finished."));
    return false;
}

void CommitWindow::reload()
{
    showHead();
    m_loadingFiles.cancel();
    loadMessage([this] {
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
    m_staging->noteShownFiles(status.unstaged);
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
