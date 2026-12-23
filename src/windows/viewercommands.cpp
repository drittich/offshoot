#include "windows/viewercommands.h"

#include "app/commandregistry.h"
#include "views/fileviewer.h"
#include "views/textview.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QAction>
#include <QApplication>
#include <QMenu>

#include <functional>

namespace
{
constexpr char syntaxSetting[] = "ShowSyntaxColors";
constexpr char wordsSetting[] = "ShowChangedWords";

/// One for each open window.
QList<ViewerCommands *> &instances()
{
    static QList<ViewerCommands *> all;
    return all;
}

KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("Viewer"));
}

const QStringList &commandIds()
{
    static const QStringList ids{
        QStringLiteral("viewer.copy"),
        QStringLiteral("viewer.selectAll"),
        QStringLiteral("viewer.find"),
        QStringLiteral("viewer.findNext"),
        QStringLiteral("viewer.findPrevious"),
        QStringLiteral("viewer.goToLine"),
        QStringLiteral("viewer.nextChange"),
        QStringLiteral("viewer.previousChange"),
        QStringLiteral("viewer.moreContext"),
        QStringLiteral("viewer.lessContext"),
        QStringLiteral("viewer.toggleEntireFile"),
        QStringLiteral("viewer.toggleWhitespace"),
        QStringLiteral("viewer.toggleSyntax"),
        QStringLiteral("viewer.toggleWords"),
    };
    return ids;
}
}

ViewerCommands::ViewerCommands(CommandRegistry *commands)
    : QObject(commands)
    , m_commands(commands)
{
    instances().append(this);
    connect(qApp, &QApplication::focusChanged, this, [this](const QWidget *, const QWidget *focused) {
        for (const QPointer<FileViewer> &viewer : std::as_const(m_viewers)) {
            if (viewer && focused && viewer->isAncestorOf(focused)) {
                setCurrent(viewer);
            }
        }
    });
}

ViewerCommands::~ViewerCommands()
{
    instances().removeOne(this);
}

void ViewerCommands::addViewer(FileViewer *viewer)
{
    if (m_viewers.isEmpty()) {
        m_current = viewer;
        addCommands(viewer);
    } else {
        for (const QString &id : commandIds()) {
            m_commands->addPanel(id, viewer);
        }
    }
    m_viewers.append(viewer);
    applyPreferences(viewer);

    connect(viewer, &FileViewer::stateChanged, this, [this, viewer] {
        if (viewer == m_current) {
            updateToggles();
        }
    });
    connect(viewer, &FileViewer::contextMenuRequested, this, [this, viewer](const QPoint &position) {
        setCurrent(viewer);
        m_commands->menu(MenuId::Viewer)->popup(position);
    });
}

void ViewerCommands::addCommands(FileViewer *viewer)
{
    enum Section {
        Edit,
        Search,
        Changes,
        Context,
        Display,
    };
    using Run = std::function<void(FileViewer *)>;
    using Applies = std::function<bool(const FileViewer *)>;
    const auto add = [this, viewer](const QString &id, const QString &text, const QString &icon, const QKeySequence &keys, Section section, const Run &run, const Applies &applies) {
        return m_commands->add({
            .id = id,
            .text = text,
            .icon = icon,
            .shortcuts = {keys},
            .panel = viewer,
            .menu = MenuId::Viewer,
            .section = section,
            .run =
                [this, run] {
                    if (m_current) {
                        run(m_current);
                    }
                },
            .isAvailable = [this, applies] { return m_current && (!applies || applies(m_current)); },
        });
    };
    const Applies hasText = [](const FileViewer *current) { return current->showsText(); };
    const Applies hasChanges = [](const FileViewer *current) { return current->showsText() && current->showsDiff(); };
    const Applies hasDiff = [](const FileViewer *current) { return current->showsDiff(); };

    add(QStringLiteral("viewer.copy"), i18nc("@action", "&Copy"), QStringLiteral("edit-copy"), Qt::CTRL | Qt::Key_C, Edit,
        [](const FileViewer *current) { current->textView()->copy(); },
        [](const FileViewer *current) { return current->showsText() && current->textView()->textCursor().hasSelection(); });
    add(QStringLiteral("viewer.selectAll"), i18nc("@action", "Select &All"), QStringLiteral("edit-select-all"), Qt::CTRL | Qt::Key_A, Edit,
        [](const FileViewer *current) { current->textView()->selectAll(); }, hasText);

    add(QStringLiteral("viewer.find"), i18nc("@action", "&Find…"), QStringLiteral("edit-find"), Qt::CTRL | Qt::Key_F, Search,
        &FileViewer::startSearch, hasText);
    add(QStringLiteral("viewer.findNext"), i18nc("@action", "Find &Next"), QStringLiteral("go-down-search"), Qt::Key_F3, Search,
        [](FileViewer *current) {
            // The same key opens the difftool while there is nothing to find.
            if (current->showsText() && current->hasSearch()) {
                current->findNext();
            } else {
                Q_EMIT current->difftoolRequested();
            }
        },
        [](const FileViewer *current) { return current->showsText() || current->showsDiff(); });
    add(QStringLiteral("viewer.findPrevious"), i18nc("@action", "Find &Previous"), QStringLiteral("go-up-search"), Qt::SHIFT | Qt::Key_F3, Search,
        &FileViewer::findPrevious, hasText);
    add(QStringLiteral("viewer.goToLine"), i18nc("@action", "&Go to Line…"), QStringLiteral("go-jump"), Qt::CTRL | Qt::Key_G, Search,
        &FileViewer::startGoToLine, hasText);

    add(QStringLiteral("viewer.nextChange"), i18nc("@action", "Next Change"), QStringLiteral("go-down"), Qt::ALT | Qt::Key_Down, Changes,
        [](const FileViewer *current) { current->textView()->goToNextChange(); }, hasChanges);
    add(QStringLiteral("viewer.previousChange"), i18nc("@action", "Previous Change"), QStringLiteral("go-up"), Qt::ALT | Qt::Key_Up, Changes,
        [](const FileViewer *current) { current->textView()->goToPreviousChange(); }, hasChanges);

    add(QStringLiteral("viewer.moreContext"), i18nc("@action", "Show More Context"), {}, Qt::CTRL | Qt::Key_Plus, Context,
        [](FileViewer *current) {
            DiffOptions options = current->diffOptions();
            if (!options.entireFile) {
                ++options.contextLines;
                current->setDiffOptions(options);
            }
        }, hasDiff);
    add(QStringLiteral("viewer.lessContext"), i18nc("@action", "Show Less Context"), {}, Qt::CTRL | Qt::Key_Minus, Context,
        [](FileViewer *current) {
            DiffOptions options = current->diffOptions();
            if (options.entireFile) {
                options.entireFile = false;
            } else if (options.contextLines > 0) {
                --options.contextLines;
            }
            current->setDiffOptions(options);
        }, hasDiff);
    add(QStringLiteral("viewer.toggleEntireFile"), i18nc("@option:check", "Show &Entire File"), {}, Qt::CTRL | Qt::Key_E, Context,
        [](FileViewer *current) {
            DiffOptions options = current->diffOptions();
            options.entireFile = !options.entireFile;
            current->setDiffOptions(options);
        }, hasDiff)->setCheckable(true);
    add(QStringLiteral("viewer.toggleWhitespace"), i18nc("@option:check", "Ignore &Whitespace Changes"), {}, Qt::CTRL | Qt::SHIFT | Qt::Key_W, Context,
        [](FileViewer *current) {
            DiffOptions options = current->diffOptions();
            options.ignoreWhitespace = !options.ignoreWhitespace;
            current->setDiffOptions(options);
        }, hasDiff)->setCheckable(true);

    add(QStringLiteral("viewer.toggleSyntax"), i18nc("@option:check", "&Syntax Colors"), {}, Qt::Key_X, Display,
        [this](const FileViewer *) { toggle(syntaxSetting); }, {})->setCheckable(true);
    add(QStringLiteral("viewer.toggleWords"), i18nc("@option:check", "Mark Changed Wor&ds"), {}, Qt::CTRL | Qt::Key_D, Display,
        [this](const FileViewer *) { toggle(wordsSetting); }, {})->setCheckable(true);
    updateToggles();
}

void ViewerCommands::setCurrent(FileViewer *viewer)
{
    if (m_current != viewer) {
        m_current = viewer;
        updateToggles();
    }
}

void ViewerCommands::updateToggles()
{
    if (!m_current) {
        return;
    }
    const DiffOptions options = m_current->diffOptions();
    m_commands->action(QStringLiteral("viewer.toggleEntireFile"))->setChecked(options.entireFile);
    m_commands->action(QStringLiteral("viewer.toggleWhitespace"))->setChecked(options.ignoreWhitespace);
    m_commands->action(QStringLiteral("viewer.toggleSyntax"))->setChecked(settings().readEntry(syntaxSetting, true));
    m_commands->action(QStringLiteral("viewer.toggleWords"))->setChecked(settings().readEntry(wordsSetting, true));
    m_commands->updateAvailability();
}

void ViewerCommands::toggle(const char *setting)
{
    KConfigGroup group = settings();
    group.writeEntry(setting, !group.readEntry(setting, true));
    for (ViewerCommands *window : std::as_const(instances())) {
        window->followPreferences();
    }
}

void ViewerCommands::followPreferences()
{
    for (const QPointer<FileViewer> &viewer : std::as_const(m_viewers)) {
        if (viewer) {
            applyPreferences(viewer);
        }
    }
    updateToggles();
}

void ViewerCommands::applyPreferences(FileViewer *viewer) const
{
    viewer->textView()->setSyntaxShown(settings().readEntry(syntaxSetting, true));
    viewer->textView()->setChangedWordsShown(settings().readEntry(wordsSetting, true));
}
