#include "views/refstree.h"

#include "repository/pathtext.h"

#include <KLocalizedString>

#include <QAction>
#include <QContextMenuEvent>
#include <QIcon>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace
{
enum ItemRole {
    /// Identifies a row across reloads.
    KeyRole = Qt::UserRole,
    /// What the search matches. Folders and sections don't have it.
    SearchRole,
    /// The commit to go to when the row is chosen.
    CommitRole,
    /// The Ref itself.
    RefRole,
    /// The Worktree itself.
    WorktreeRole,
};

/// Positions of the top-level rows that start open.
enum Section {
    BranchesSection,
    RemotesSection,
    WorktreesSection = 4,
};

const QString branchesKey = QStringLiteral("branches");
const QString remotesKey = QStringLiteral("remotes");
const QString tagsKey = QStringLiteral("tags");
const QString stashesKey = QStringLiteral("stashes");
const QString worktreesKey = QStringLiteral("worktrees");

QString withCount(const QString &name, qsizetype count)
{
    return i18nc("@item name (number of items in it)", "%1 (%2)", name, count);
}

/// Builds the rows of one reload.
class Builder
{
public:
    QTreeWidgetItem *section(const QString &key, const QString &name, const QString &icon, qsizetype count)
    {
        QTreeWidgetItem *item = group(nullptr, key, withCount(name, count), icon);
        m_sections.append(item);
        return item;
    }

    QTreeWidgetItem *group(QTreeWidgetItem *parent, const QString &key, const QString &text, const QString &icon)
    {
        auto *item = new QTreeWidgetItem(parent, {text});
        item->setData(0, KeyRole, key);
        item->setIcon(0, QIcon::fromTheme(icon));
        return item;
    }

    /// Adds a ref below @p parent, in a folder for each part of @p path before a slash.
    QTreeWidgetItem *ref(QTreeWidgetItem *parent, const Ref &ref, const QString &path, const QString &icon)
    {
        const QStringList parts = path.split(QLatin1Char('/'));
        for (qsizetype level = 0; level < parts.size() - 1; ++level) {
            const QString key = parent->data(0, KeyRole).toString() + QLatin1Char('/') + parts[level];
            QTreeWidgetItem *&folder = m_folders[key];
            if (!folder) {
                folder = group(parent, key, parts[level], QStringLiteral("folder"));
            }
            parent = folder;
        }
        QTreeWidgetItem *item = group(parent, QString::fromUtf8(ref.fullName), parts.last(), icon);
        item->setData(0, SearchRole, ref.name);
        item->setData(0, CommitRole, ref.commit);
        item->setData(0, RefRole, QVariant::fromValue(ref));
        item->setToolTip(0, ref.name);
        return item;
    }

    QList<QTreeWidgetItem *> sections() const
    {
        return m_sections;
    }

private:
    QList<QTreeWidgetItem *> m_sections;
    QHash<QString, QTreeWidgetItem *> m_folders;
};

/// Adds what only local branches have: the mark on the current one and the state against the upstream.
void describeLocalBranch(QTreeWidgetItem *item, const Ref &ref)
{
    const QString name = item->text(0);
    QStringList description{name};
    if (ref.isCurrent) {
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
        item->setIcon(0, QIcon::fromTheme(QStringLiteral("checkmark")));
        description << i18n("current branch");
    }

    const Ref::Upstream &upstream = ref.upstream;
    if (upstream.isMissing) {
        item->setText(0, i18nc("@item branch whose upstream was deleted", "%1 (no upstream)", name));
        description << i18n("its upstream %1 no longer exists", upstream.name);
    } else if (upstream.ahead > 0 && upstream.behind > 0) {
        item->setText(0, i18nc("@item branch (commits ahead and behind)", "%1 (%2↑ %3↓)", name, upstream.ahead, upstream.behind));
        description << i18n("%1 ahead of and %2 behind %3", upstream.ahead, upstream.behind, upstream.name);
    } else if (upstream.ahead > 0) {
        item->setText(0, i18nc("@item branch (commits ahead)", "%1 (%2↑)", name, upstream.ahead));
        description << i18n("%1 ahead of %2", upstream.ahead, upstream.name);
    } else if (upstream.behind > 0) {
        item->setText(0, i18nc("@item branch (commits behind)", "%1 (%2↓)", name, upstream.behind));
        description << i18n("%1 behind %2", upstream.behind, upstream.name);
    } else if (!upstream.name.isEmpty()) {
        description << i18n("level with %1", upstream.name);
    }
    item->setData(0, Qt::AccessibleTextRole, description.join(QStringLiteral(", ")));
    description.first() = ref.name;
    item->setToolTip(0, description.join(QLatin1Char('\n')));
}

/// Adds a worktree with what it has checked out and its state.
void addWorktree(Builder &builder, QTreeWidgetItem *section, const Worktree &worktree)
{
    const QString name = pathText(worktree.name());
    const QString branch = QString::fromUtf8(worktree.branch.startsWith("refs/heads/") ? worktree.branch.sliced(qstrlen("refs/heads/")) : worktree.branch);
    QString text;
    QStringList description{name};
    QString icon = QStringLiteral("folder");
    if (worktree.isBare) {
        text = i18nc("@item bare repository, which has no files", "%1: bare", name);
        description << i18nc("a repository without files", "bare");
    } else if (worktree.branch.isEmpty()) {
        text = i18nc("@item worktree: its commit", "%1: %2", name, worktree.shortCommit);
        description << i18n("detached at %1", worktree.shortCommit);
    } else {
        text = i18nc("@item worktree: its branch", "%1: %2", name, branch);
        description << i18nc("worktree that has a branch checked out", "on %1", branch);
    }
    const QString searched = text;

    QStringList marks;
    if (worktree.isMain) {
        marks << i18n("main worktree");
        description << marks.last();
    }
    if (worktree.isLocked) {
        icon = QStringLiteral("object-locked");
        marks << i18nc("worktree", "locked");
        description << (worktree.lockReason.isEmpty() ? marks.last() : i18nc("worktree", "locked: %1", worktree.lockReason));
    }
    if (worktree.isMissing) {
        icon = QStringLiteral("data-warning");
        marks << i18n("folder missing");
        description << marks.last();
    } else if (worktree.isPrunable) {
        icon = QStringLiteral("data-warning");
        marks << i18nc("worktree", "broken");
        description << i18n("broken, because its folder is no longer connected to the repository");
    }
    if (!marks.isEmpty()) {
        text = i18nc("@item worktree (its state)", "%1 (%2)", text, marks.join(QStringLiteral(", ")));
    }
    if (worktree.isOpen) {
        icon = QStringLiteral("checkmark");
        description << i18n("open in this window");
    }

    const QString path = pathText(worktree.path);
    QTreeWidgetItem *item = builder.group(section, worktreesKey + QLatin1Char('/') + path, text, icon);
    if (worktree.isOpen) {
        QFont font = item->font(0);
        font.setBold(true);
        item->setFont(0, font);
    }
    item->setData(0, SearchRole, searched);
    item->setData(0, CommitRole, worktree.commit);
    item->setData(0, WorktreeRole, QVariant::fromValue(worktree));
    item->setData(0, Qt::AccessibleTextRole, description.join(QStringLiteral(", ")));
    description.first() = path;
    const QString toolTip = description.join(QLatin1Char('\n'));
    // Paths and reasons can look like formatted text.
    item->setToolTip(0,
                     Qt::mightBeRichText(toolTip)
                         ? QStringLiteral("<p style=\"white-space: pre-wrap\">%1</p>").arg(toolTip.toHtmlEscaped())
                         : toolTip);
}

QList<QTreeWidgetItem *> buildRows(const Refs &refs, const QList<Worktree> &worktrees)
{
    const auto count = [&refs](Ref::Kind kind) {
        return std::ranges::count(refs.all, kind, &Ref::kind);
    };

    QMap<QString, int> remotes;
    for (const QString &remote : refs.remotes) {
        remotes.insert(remote, 0);
    }
    for (const Ref &ref : refs.all) {
        if (ref.kind == Ref::Kind::RemoteBranch) {
            ++remotes[refs.remoteOf(ref)];
        }
    }

    Builder builder;
    QTreeWidgetItem *branches =
        builder.section(branchesKey, i18nc("@item", "Branches"), QStringLiteral("vcs-branch"), count(Ref::Kind::LocalBranch));
    QTreeWidgetItem *remotesSection = builder.section(remotesKey, i18nc("@item", "Remotes"), QStringLiteral("folder-remote"), remotes.size());
    QTreeWidgetItem *tags = builder.section(tagsKey, i18nc("@item", "Tags"), QStringLiteral("tag"), count(Ref::Kind::Tag));
    QTreeWidgetItem *stashes = builder.section(stashesKey, i18nc("@item", "Stashes"), QStringLiteral("vcs-stash"), count(Ref::Kind::Stash));

    QHash<QString, QTreeWidgetItem *> remoteItems;
    for (const auto &[remote, branchCount] : remotes.asKeyValueRange()) {
        const QString key = remotesKey + QLatin1Char('/') + remote;
        remoteItems.insert(remote, builder.group(remotesSection, key, withCount(remote, branchCount), QStringLiteral("folder-remote")));
    }

    for (const Ref &ref : refs.all) {
        switch (ref.kind) {
        case Ref::Kind::LocalBranch:
            describeLocalBranch(builder.ref(branches, ref, ref.name, QStringLiteral("vcs-branch")), ref);
            break;
        case Ref::Kind::RemoteBranch:
            builder.ref(remoteItems.value(refs.remoteOf(ref)), ref, refs.nameOnRemote(ref), QStringLiteral("vcs-branch"));
            break;
        case Ref::Kind::Tag:
            builder.ref(tags, ref, ref.name, QStringLiteral("tag"));
            break;
        case Ref::Kind::Stash: {
            const QString text = i18nc("@item stash: its message", "%1: %2", ref.name, ref.message);
            QTreeWidgetItem *item = builder.group(stashes, ref.commit, text, QStringLiteral("vcs-stash"));
            item->setData(0, SearchRole, text);
            item->setData(0, RefRole, QVariant::fromValue(ref));
            item->setToolTip(0, text);
            break;
        }
        }
    }

    // Most repositories have only the main one, which says nothing new.
    if (worktrees.size() > 1) {
        QTreeWidgetItem *section = builder.section(worktreesKey, i18nc("@item", "Worktrees"), QStringLiteral("folder"), worktrees.size());
        for (const Worktree &worktree : worktrees) {
            addWorktree(builder, section, worktree);
        }
    }
    return builder.sections();
}

/// Hides the refs that don't match and the folders left empty. Returns whether anything is left.
bool filterItem(QTreeWidgetItem *item, const QString &text)
{
    bool matches = text.isEmpty() || item->data(0, SearchRole).toString().contains(text, Qt::CaseInsensitive);
    for (int child = 0; child < item->childCount(); ++child) {
        matches = filterItem(item->child(child), text) || matches;
    }
    item->setHidden(!matches);
    return matches;
}
}

RefsTree::RefsTree(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit)
    , m_tree(new QTreeWidget)
{
    m_search->setObjectName(QStringLiteral("refsSearch"));
    m_search->setPlaceholderText(i18n("Search branches and tags"));
    m_search->setAccessibleName(i18n("Search branches and tags"));
    m_search->setClearButtonEnabled(true);

    m_tree->setObjectName(QStringLiteral("refsTree"));
    m_tree->setAccessibleName(i18n("Branches and tags"));
    m_tree->setHeaderHidden(true);
    m_tree->setUniformRowHeights(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_search);
    layout->addWidget(m_tree, 1);
    setFocusProxy(m_tree);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, &RefsTree::selectedRefChanged);
    connect(m_tree, &QTreeWidget::currentItemChanged, this, &RefsTree::choose);
    // Clicking the current ref again returns to its commit.
    connect(m_tree, &QTreeWidget::itemClicked, this, &RefsTree::choose);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (selectedRef()) {
            Q_EMIT refDoubleClicked();
        } else if (selectedWorktree()) {
            Q_EMIT worktreeDoubleClicked();
        }
    });
    connect(m_search, &QLineEdit::textChanged, this, &RefsTree::search);

    auto *leave = new QAction(m_search);
    leave->setShortcut(Qt::Key_Escape);
    leave->setShortcutContext(Qt::WidgetShortcut);
    connect(leave, &QAction::triggered, this, [this] {
        m_search->clear();
        m_tree->setFocus(Qt::ShortcutFocusReason);
    });
    m_search->addAction(leave);
}

void RefsTree::startSearch()
{
    m_search->setFocus(Qt::ShortcutFocusReason);
    m_search->selectAll();
}

void RefsTree::clear()
{
    m_loading.cancel();
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();
    m_search->clear();
    m_refs = {};
    m_worktrees.clear();
    Q_EMIT selectedRefChanged();
}

const Refs &RefsTree::refs() const
{
    return m_refs;
}

const QList<Worktree> &RefsTree::worktrees() const
{
    return m_worktrees;
}

std::optional<Ref> RefsTree::selectedRef() const
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || item->isHidden() || !item->data(0, RefRole).isValid()) {
        return {};
    }
    return item->data(0, RefRole).value<Ref>();
}

std::optional<Worktree> RefsTree::selectedWorktree() const
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    if (!item || item->isHidden() || !item->data(0, WorktreeRole).isValid()) {
        return {};
    }
    return item->data(0, WorktreeRole).value<Worktree>();
}

void RefsTree::contextMenuEvent(QContextMenuEvent *event)
{
    const QTreeWidgetItem *item = m_tree->currentItem();
    // The heading of the worktrees has a menu too, to create one.
    const bool isWorktreesHeading = item && item->childCount() > 0 && item->child(0)->data(0, WorktreeRole).isValid();
    if (!item || (!selectedRef() && !selectedWorktree() && !isWorktreesHeading)) {
        return;
    }
    const QWidget *viewport = m_tree->viewport();
    if (event->reason() == QContextMenuEvent::Keyboard) {
        Q_EMIT contextMenuRequested(viewport->mapToGlobal(m_tree->visualItemRect(item).center()));
    } else if (m_tree->itemAt(viewport->mapFromGlobal(event->globalPos())) == item) {
        Q_EMIT contextMenuRequested(event->globalPos());
    }
}

void RefsTree::load(const std::shared_ptr<Repository> &repository)
{
    m_loading = repository->loadWorktrees([this, repository](const std::expected<QList<Worktree>, GitError> &result) {
        if (result) {
            m_worktrees = *result;
        } else {
            Q_EMIT worktreesFailed(result.error());
        }
        loadRefs(repository);
    });
}

void RefsTree::loadRefs(const std::shared_ptr<Repository> &repository)
{
    m_loading = repository->loadRefs([this](const std::expected<Refs, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_refs = *result;
        show();
        Q_EMIT loaded(*result);
    });
}

void RefsTree::choose(const QTreeWidgetItem *item)
{
    if (!item) {
        return;
    }
    if (const QVariant ref = item->data(0, RefRole); ref.isValid() && ref.value<Ref>().kind == Ref::Kind::Stash) {
        Q_EMIT stashChosen(ref.value<Ref>());
        return;
    }
    const QString commit = item->data(0, CommitRole).toString();
    if (!commit.isEmpty()) {
        Q_EMIT commitChosen(commit);
    }
}

void RefsTree::show()
{
    // Rebuilding the rows isn't the user choosing another ref.
    const QSignalBlocker blocker(m_tree);
    QSet<QString> open = openKeys();
    // These start open. While a section is empty, nobody has had the chance to close it.
    for (const auto &[section, key] : {std::pair(BranchesSection, branchesKey), std::pair(RemotesSection, remotesKey), std::pair(WorktreesSection, worktreesKey)}) {
        const QTreeWidgetItem *item = m_tree->topLevelItem(section);
        if (!item || item->childCount() == 0) {
            open.insert(key);
        }
    }
    const QTreeWidgetItem *current = m_tree->currentItem();
    const QString currentKey = current ? current->data(0, KeyRole).toString() : QString();

    m_tree->clear();
    m_tree->addTopLevelItems(buildRows(m_refs, m_worktrees));
    setOpenKeys(open);
    for (QTreeWidgetItemIterator item(m_tree); !currentKey.isEmpty() && *item; ++item) {
        if ((*item)->data(0, KeyRole).toString() == currentKey) {
            m_tree->setCurrentItem(*item);
            break;
        }
    }
    filter();
}

void RefsTree::search(const QString &text)
{
    const QString previous = m_searchText;
    m_searchText = text.trimmed();
    if (previous.isEmpty() && !m_searchText.isEmpty()) {
        m_openBeforeSearch = openKeys();
    }
    filter();
    if (!previous.isEmpty() && m_searchText.isEmpty()) {
        setOpenKeys(m_openBeforeSearch);
    }
}

void RefsTree::filter()
{
    for (int section = 0; section < m_tree->topLevelItemCount(); ++section) {
        filterItem(m_tree->topLevelItem(section), m_searchText);
    }
    if (!m_searchText.isEmpty()) {
        m_tree->expandAll();
    }
    // The selected ref may have been hidden or shown again.
    Q_EMIT selectedRefChanged();
}

QSet<QString> RefsTree::openKeys() const
{
    QSet<QString> keys;
    for (QTreeWidgetItemIterator item(m_tree, QTreeWidgetItemIterator::HasChildren); *item; ++item) {
        if ((*item)->isExpanded()) {
            keys.insert((*item)->data(0, KeyRole).toString());
        }
    }
    return keys;
}

void RefsTree::setOpenKeys(const QSet<QString> &keys)
{
    for (QTreeWidgetItemIterator item(m_tree, QTreeWidgetItemIterator::HasChildren); *item; ++item) {
        (*item)->setExpanded(keys.contains((*item)->data(0, KeyRole).toString()));
    }
}
