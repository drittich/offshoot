#include "windows/conflictwindow.h"

#include "app/commandregistry.h"
#include "views/conflictsides.h"
#include "views/diffpanel.h"
#include "views/operationnotice.h"
#include "views/pathtext.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/viewercommands.h"

#include <KLocalizedString>

#include <QAction>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QSplitter>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
/// Names contain whatever the user typed, but an action takes "&" for an accelerator.
QString actionText(QString text)
{
    return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

ChangedFile changedFile(const Conflict &conflict, const QString &root)
{
    const QFileInfo onDisk(root + QLatin1Char('/') + QFile::decodeName(conflict.path));
    return {
        .status = ChangedFile::Status::Conflicted,
        .path = conflict.path,
        .oldPath = {},
        .oldMode = conflict.ours.mode,
        // What matters is only whether the file is there.
        .newMode = onDisk.exists() || onDisk.isSymLink() ? qMax(conflict.ours.mode, conflict.theirs.mode) : 0,
        .oldId = conflict.ours.id,
        .newId = {},
    };
}
}

void stageResolved(MainWindow *window, const QList<ChangedFile> &files, QWidget *origin)
{
    const QString failure = i18n("The files could not be marked as resolved.");
    const auto stage = [=, origin = QPointer(origin)] {
        window->actions()->run(
            failure,
            [files](const Repository &repository, const auto &done) {
                repository.stage(files, done);
            },
            origin);
    };
    QList<QByteArray> paths;
    for (const ChangedFile &file : files) {
        if (file.status == ChangedFile::Status::Conflicted) {
            paths << file.path;
        }
    }
    window->actions()->prepare<QList<QByteArray>>(
        failure,
        [paths](const Repository &repository, const auto &done) {
            return repository.loadConflictMarkers(paths, done);
        },
        [=, origin = QPointer(origin)](const QList<QByteArray> &unfinished) {
            if (unfinished.isEmpty()) {
                stage();
                return;
            }
            QStringList names;
            for (const QByteArray &path : unfinished) {
                names << pathText(path);
            }
            confirmAction(window,
                          {
                              .question = i18np("Mark a file as resolved that still contains conflict markers?",
                                                "Mark %1 files as resolved that still contain conflict markers?",
                                                names.size()),
                              .consequences = i18n("The lines starting with <<<<<<<, ======= or >>>>>>> would be committed as they are:"),
                              .items = names,
                              .button = i18nc("@action:button", "Mark as Resolved"),
                              .icon = {},
                          },
                          stage,
                          origin);
        });
}

ConflictWindow::ConflictWindow(MainWindow *mainWindow)
    : SecondaryWindow(mainWindow)
    , m_sides(new QLabel)
    , m_files(new QTreeWidget)
    , m_hint(new QLabel)
    , m_diff(new DiffPanel)
    , m_continue(new QToolButton)
{
    setObjectName(QStringLiteral("conflictWindow"));
    setCaption(i18nc("@title:window repository", "Resolve Conflicts (%1)", repository()->name()));
    addCommands();
    viewerCommands()->addViewer(m_diff->viewer());
    setContents(createContents());
    resize(1000, 600);
    setAutoSaveSettings(QStringLiteral("ConflictWindow"));

    connect(m_files, &QTreeWidget::itemSelectionChanged, this, [this] {
        updateActions();
        showSelectedFile();
    });
    connect(m_files, &QTreeWidget::itemActivated, m_mergeTool, &QAction::trigger);
    connect(m_diff, &DiffPanel::loadFailed, this, [this](const GitError &error) {
        showError(i18n("The changes could not be read."), error);
    });
    connect(mainWindow->operationNotice(), &OperationNotice::loaded, this, &ConflictWindow::showOperation);
    showOperation();
    m_files->setFocus();
}

QWidget *ConflictWindow::createContents()
{
    m_sides->setObjectName(QStringLiteral("conflictSides"));
    m_sides->setTextFormat(Qt::PlainText);
    m_sides->setWordWrap(true);
    m_sides->setMargin(6);

    m_files->setObjectName(QStringLiteral("conflictedFiles"));
    m_files->setAccessibleName(i18n("Files in conflict"));
    m_files->setHeaderLabels({i18nc("@title:column", "File"), i18nc("@title:column", "Conflict")});
    m_files->setRootIsDecorated(false);
    m_files->setUniformRowHeights(true);
    m_files->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_files->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_files->setContextMenuPolicy(Qt::ActionsContextMenu);

    m_hint->setObjectName(QStringLiteral("conflictHint"));
    m_hint->setTextFormat(Qt::PlainText);
    m_hint->setWordWrap(true);

    m_continue->setDefaultAction(mainWindow()->commands()->action(QStringLiteral("operation.continue")));
    m_continue->setObjectName(QStringLiteral("continueOperation"));

    auto *resolving = new QWidget;
    auto *layout = new QVBoxLayout(resolving);
    layout->setContentsMargins(4, 0, 0, 4);
    layout->addWidget(m_files, 1);
    layout->addWidget(m_hint);
    const auto addButton = [layout](QToolButton *button) {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        layout->addWidget(button);
    };
    // One below the other, because the names of the sides can be long.
    for (QAction *action : {m_mergeTool, m_useOurs, m_useTheirs, m_markResolved}) {
        m_files->addAction(action);
        auto *button = new QToolButton;
        button->setDefaultAction(action);
        button->setObjectName(action->objectName().section(QLatin1Char('.'), 1));
        addButton(button);
    }
    addButton(m_continue);

    auto *splitter = new QSplitter(Qt::Horizontal);
    splitter->setChildrenCollapsible(false);
    splitter->addWidget(resolving);
    splitter->addWidget(m_diff);
    splitter->setSizes({450, 550});

    auto *contents = new QWidget;
    auto *contentsLayout = new QVBoxLayout(contents);
    contentsLayout->setContentsMargins({});
    contentsLayout->setSpacing(0);
    contentsLayout->addWidget(m_sides);
    contentsLayout->addWidget(splitter, 1);
    return contents;
}

void ConflictWindow::addCommands()
{
    const auto canUse = [this](ConflictSide side) {
        const QList<Conflict> selected = selectedConflicts();
        return !selected.isEmpty() && std::ranges::all_of(selected, [side](const Conflict &conflict) {
            return conflict.canUse(side);
        });
    };
    m_mergeTool = commands()->add({
        .id = QStringLiteral("conflictWindow.mergeTool"),
        .text = i18nc("@action", "Open in &Merge Tool"),
        .icon = QStringLiteral("document-open"),
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { openMergeTool(); },
        .isAvailable =
            [this] {
                const QList<Conflict> selected = selectedConflicts();
                return selected.size() == 1 && selected.first().canUseMergeTool();
            },
    });
    // These two get their texts from the operation.
    m_useOurs = commands()->add({
        .id = QStringLiteral("conflictWindow.useOurs"),
        .text = i18nc("@action", "Use the Current Version…"),
        .icon = {},
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { useSide(ConflictSide::Ours); },
        .isAvailable = [canUse] { return canUse(ConflictSide::Ours); },
    });
    m_useTheirs = commands()->add({
        .id = QStringLiteral("conflictWindow.useTheirs"),
        .text = i18nc("@action", "Use the Other Version…"),
        .icon = {},
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { useSide(ConflictSide::Theirs); },
        .isAvailable = [canUse] { return canUse(ConflictSide::Theirs); },
    });
    m_markResolved = commands()->add({
        .id = QStringLiteral("conflictWindow.markResolved"),
        .text = i18nc("@action", "Mark as &Resolved"),
        .icon = QStringLiteral("dialog-ok"),
        .shortcuts = {},
        .changesRepository = true,
        .run = [this] { markResolved(); },
        .isAvailable = [this] { return !selectedConflicts().isEmpty(); },
    });
    commands()->add({
        .id = QStringLiteral("conflictWindow.refresh"),
        .text = i18nc("@action", "&Refresh"),
        .icon = QStringLiteral("view-refresh"),
        .shortcuts = {Qt::Key_F5},
        .run = [this] { mainWindow()->refresh(); },
        .isAvailable = {},
    });
}

void ConflictWindow::showOperation()
{
    const Operation operation = mainWindow()->operationNotice()->operation();
    if (operation.kind == Operation::Kind::None) {
        close();
        return;
    }
    // In a rebase, the same file can be in conflict again for the next commit.
    const bool isSameStep = operation.commit == m_operation.commit;
    QList<QByteArray> selected;
    int firstSelected = 0;
    if (const QList<Conflict> conflicts = selectedConflicts(); isSameStep && !conflicts.isEmpty()) {
        for (const Conflict &conflict : conflicts) {
            selected << conflict.path;
        }
        firstSelected = int(m_operation.conflicts.indexOf(conflicts.first()));
    }
    m_operation = operation;

    const ConflictSides sides = conflictSides(m_operation, mainWindow()->head());
    m_sides->setText(i18nc("@info name of a branch or commit, what it is", "%1: %2", sides.ours.name, sides.ours.role) + QLatin1Char('\n')
                     + i18nc("@info name of a branch or commit, what it is", "%1: %2", sides.theirs.name, sides.theirs.role));
    m_useOurs->setText(actionText(i18nc("@action take this side's version of a file", "Use %1…", sides.ours.name)));
    m_useTheirs->setText(actionText(i18nc("@action take this side's version of a file", "Use %1…", sides.theirs.name)));

    {
        const QSignalBlocker blocker(m_files);
        m_files->clear();
        for (const Conflict &conflict : std::as_const(m_operation.conflicts)) {
            const QString description = describeConflict(conflict, sides);
            auto *item = new QTreeWidgetItem(m_files, {pathText(conflict.path), description});
            item->setToolTip(1, description);
        }
        for (qsizetype row = 0; row < m_operation.conflicts.size(); ++row) {
            if (selected.contains(m_operation.conflicts[row].path)) {
                QTreeWidgetItem *item = m_files->topLevelItem(int(row));
                if (m_files->selectedItems().isEmpty()) {
                    m_files->setCurrentItem(item);
                }
                item->setSelected(true);
            }
        }
        if (m_files->selectedItems().isEmpty() && m_files->topLevelItemCount() > 0) {
            // The one after those that were resolved.
            m_files->setCurrentItem(m_files->topLevelItem(qMin(firstSelected, m_files->topLevelItemCount() - 1)));
        }
    }
    m_continue->setVisible(m_operation.canBeFinished());
    updateActions();
    showSelectedFile();
}

void ConflictWindow::updateActions()
{
    const QList<Conflict> selected = selectedConflicts();
    QString hint;
    if (m_operation.conflicts.isEmpty()) {
        hint = i18n("All conflicts are resolved.");
        if (m_operation.canBeFinished()) {
            hint += QLatin1Char(' ') + i18n("Continue to commit the result.");
        }
    } else if (!std::ranges::all_of(selected, [](const Conflict &conflict) { return conflict.canUse(ConflictSide::Ours) && conflict.canUse(ConflictSide::Theirs); })) {
        hint = i18n("Both sides renamed a file, and Git has already combined their changes here as far as it could. Edit the result and mark it as resolved, or use the other side to delete it.");
    } else if (selected.size() == 1 && !selected.first().canUseMergeTool()) {
        hint = i18n("A merge tool needs an ordinary file on both sides. Use one side, or edit the file and mark it as resolved.");
    }
    m_hint->setText(hint);
    m_hint->setVisible(!hint.isEmpty());
    commands()->updateAvailability();
}

QList<Conflict> ConflictWindow::selectedConflicts() const
{
    QList<Conflict> conflicts;
    for (int row = 0; row < m_files->topLevelItemCount(); ++row) {
        if (m_files->topLevelItem(row)->isSelected()) {
            conflicts << m_operation.conflicts[row];
        }
    }
    return conflicts;
}

void ConflictWindow::showSelectedFile()
{
    const QList<Conflict> selected = selectedConflicts();
    if (selected.size() != 1) {
        m_diff->clear();
        return;
    }
    m_diff->showFile(repository(),
                     {.from = Revision::Kind::Index, .to = Revision::Kind::WorkingDirectory},
                     changedFile(selected.first(), repository()->root()));
}

void ConflictWindow::openMergeTool()
{
    const Conflict conflict = selectedConflicts().first();
    mainWindow()->actions()->prepare<QString>(
        i18n("The merge tool could not be opened."),
        [](const Repository &repository, const auto &done) {
            return repository.loadMergeTool(done);
        },
        [self = QPointer(this), conflict](const QString &tool) {
            if (!self) {
                return;
            }
            if (tool.isEmpty()) {
                self->showMessage(i18n("No merge tool is configured in Git. To use KDiff3, for example, install it and run:\ngit config --global merge.tool kdiff3"),
                                  KMessageWidget::Warning);
                return;
            }
            self->runMergeTool(conflict, tool);
        });
}

void ConflictWindow::runMergeTool(const Conflict &conflict, const QString &tool)
{
    const QString file = pathText(conflict.path);
    showMessage(i18n("“%1” is open in the merge tool %2. Save the result and close it to go on.", file, tool));
    mainWindow()->actions()->run(
        i18n("The merge tool could not be run."),
        [self = QPointer(this), conflict, file, tool](const Repository &repository, const auto &done) {
            repository.runMergeTool(conflict, [=](const std::expected<MergeToolResult, GitError> &result) {
                if (self) {
                    self->hideMessage();
                    if (result && !result->isResolved) {
                        self->showMessage(i18n("“%1” is still in conflict. This is what the merge tool %2 reported:", file, tool) + QLatin1Char('\n')
                                              + result->output,
                                          KMessageWidget::Warning);
                    }
                }
                done(result.transform([](const MergeToolResult &) { }));
            });
        },
        this);
}

void ConflictWindow::useSide(ConflictSide side)
{
    const QList<Conflict> conflicts = selectedConflicts();
    const ConflictSides sides = conflictSides(m_operation, mainWindow()->head());
    const QString used = sides.side(side).name;
    const QString dropped = sides.side(side == ConflictSide::Ours ? ConflictSide::Theirs : ConflictSide::Ours).name;
    QStringList items;
    for (const Conflict &conflict : conflicts) {
        const QString path = pathText(conflict.path);
        items << (conflict.version(side).exists() ? path : i18nc("@item path of a file", "%1 (will be deleted)", path));
    }
    confirmAction(mainWindow(),
                  {
                      .question = i18np("Use %2 for this file?", "Use %2 for these %1 files?", conflicts.size(), used),
                      .consequences = i18n("The whole file will be as it is in %1. What %2 changed in it, and any edits of yours since, will be lost:", used, dropped),
                      .items = items,
                      .button = i18nc("@action:button", "Use This Version"),
                      .icon = {},
                  },
                  [=, this] {
                      hideMessage();
                      mainWindow()->actions()->run(
                          i18n("The conflicts could not be resolved."),
                          [=](const Repository &repository, const auto &done) {
                              repository.useSide(conflicts, side, done);
                          },
                          this);
                  },
                  this);
}

void ConflictWindow::markResolved()
{
    hideMessage();
    QList<ChangedFile> files;
    for (const Conflict &conflict : selectedConflicts()) {
        files << changedFile(conflict, repository()->root());
    }
    stageResolved(mainWindow(), files, this);
}
