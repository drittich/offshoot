#include "windows/createworktreedialog.h"

#include "repository/pathtext.h"
#include "repository/refname.h"
#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
bool isEmptyFolder(const QString &path)
{
    return QFileInfo(path).isDir() && QDir(path).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
}

/// Also true for a link that leads nowhere.
bool exists(const QString &path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

/// The path without links, as far as it exists.
QString resolved(const QString &path)
{
    QString existing = QDir::cleanPath(path);
    QString rest;
    while (!QFileInfo::exists(existing) && existing.lastIndexOf(QLatin1Char('/')) > 0) {
        const qsizetype slash = existing.lastIndexOf(QLatin1Char('/'));
        rest.prepend(existing.sliced(slash));
        existing.truncate(slash);
    }
    const QString canonical = QFileInfo(existing).canonicalFilePath();
    return QDir::cleanPath((canonical.isEmpty() ? existing : canonical) + rest);
}

/// Lines the widget up with the text of the option above it.
QLayout *indented(QWidget *widget)
{
    const QStyle *style = widget->style();
    auto *layout = new QHBoxLayout;
    layout->setContentsMargins(style->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth) + style->pixelMetric(QStyle::PM_RadioButtonLabelSpacing), 0, 0, 0);
    layout->addWidget(widget);
    return layout;
}
}

CreateWorktreeDialog::CreateWorktreeDialog(const WorktreeSource &source,
                                           const QList<Ref> &refs,
                                           const QList<Worktree> &worktrees,
                                           const QString &root,
                                           QWidget *parent)
    : QDialog(parent)
    , m_source(source)
    , m_refs(refs)
    , m_worktrees(worktrees)
    , m_root(root)
    , m_useExisting(new QRadioButton(i18nc("@option:radio", "&Existing branch")))
    , m_existing(new QComboBox)
    , m_existingState(createText({}))
    , m_name(new QLineEdit)
    , m_folder(new QLineEdit)
    , m_open(new QCheckBox(i18nc("@option:check", "&Open the new worktree in this window")))
    , m_problem(createText({}))
{
    setObjectName(QStringLiteral("createWorktreeDialog"));
    setWindowTitle(i18nc("@title:window", "Create Worktree"));

    // Next to the main worktree, wherever this one is.
    QString main = root;
    bool isBare = false;
    if (!worktrees.isEmpty()) {
        const QString path = QFile::decodeName(worktrees.first().path);
        isBare = worktrees.first().isBare;
        // If the Git directory is separate, Git gives that instead of the folder.
        if (isBare || QFileInfo::exists(path + QStringLiteral("/.git"))) {
            main = path;
        }
    }
    m_parentFolder = QFileInfo(main).path();
    m_prefix = QFileInfo(main).fileName();
    if (isBare) {
        if (m_prefix.endsWith(QLatin1String(".git"))) {
            m_prefix.chop(4);
        }
        // Such as "project/.bare", which has its worktrees beside it.
        if (m_prefix.startsWith(QLatin1Char('.'))) {
            m_prefix.clear();
        }
    }

    auto *start = new QLabel(fontMetrics().elidedText(source.name, Qt::ElideRight, 60 * fontMetrics().averageCharWidth()));
    start->setTextFormat(Qt::PlainText);

    auto *options = new QVBoxLayout;
    m_useExisting->setObjectName(QStringLiteral("useExisting"));
    options->addWidget(m_useExisting);
    m_existing->setObjectName(QStringLiteral("existingBranch"));
    m_existing->setAccessibleName(i18n("Existing branch"));
    for (const Ref &branch : source.branches) {
        m_existing->addItem(QIcon::fromTheme(QStringLiteral("vcs-branch")), branch.name, QVariant::fromValue(branch));
    }
    m_existingState->setObjectName(QStringLiteral("existingState"));
    options->addLayout(indented(m_existing));
    options->addLayout(indented(m_existingState));
    m_createNew = addOption(options, QStringLiteral("createNew"), i18nc("@option:radio", "&New branch"), i18n("It starts at this commit."));
    m_name->setObjectName(QStringLiteral("branchName"));
    m_name->setPlaceholderText(i18n("Name of the new branch"));
    m_name->setAccessibleName(i18n("Name of the new branch"));
    m_name->setText(source.newBranch);
    options->addLayout(indented(m_name));
    if (source.remoteBranch) {
        m_track = new QCheckBox(i18nc("@option:check", "&Track “%1”", source.remoteBranch->name));
        m_track->setObjectName(QStringLiteral("trackRemote"));
        m_track->setToolTip(i18n("Pull and push then use the remote branch."));
        m_track->setChecked(true);
        options->addLayout(indented(m_track));
    }
    m_detach = addOption(options,
                         QStringLiteral("detach"),
                         i18nc("@option:radio", "No &branch (detached HEAD)"),
                         i18n("For looking at this commit, building or testing. Commits you make there are on no branch, and are easily lost."));

    m_folder->setObjectName(QStringLiteral("worktreeFolder"));
    auto *browse = new QPushButton(QIcon::fromTheme(QStringLiteral("document-open-folder")), i18nc("@action:button", "B&rowse…"));
    browse->setObjectName(QStringLiteral("browseFolder"));
    browse->setAutoDefault(false);
    auto *folder = new QHBoxLayout;
    folder->addWidget(m_folder, 1);
    folder->addWidget(browse);

    m_open->setObjectName(QStringLiteral("openWorktree"));

    auto *form = new QFormLayout;
    form->addRow(i18nc("@label what the worktree is created from", "From:"), start);
    form->addRow(i18nc("@label", "Check out:"), options);
    auto *folderLabel = new QLabel(i18nc("@label:textbox", "&Folder:"));
    folderLabel->setBuddy(m_folder);
    form->addRow(folderLabel, folder);
    form->addRow(QString(), m_open);

    m_problem->setObjectName(QStringLiteral("worktreeProblem"));
    // Room for a few lines, so that the dialog doesn't change size while typing.
    m_problem->setMinimumHeight(3 * fontMetrics().lineSpacing());
    m_problem->setAlignment(Qt::AlignTop);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setText(i18nc("@action:button", "Create"));
    m_accept->setIcon(QIcon::fromTheme(QStringLiteral("folder-new")));

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    setMinimumWidth(80 * fontMetrics().averageCharWidth());

    // Prefer a branch that can be used.
    const auto isFree = [this](const Ref &branch) {
        return !userOf(branch);
    };
    const auto free = std::ranges::find_if(source.branches, isFree);
    if (free != source.branches.end()) {
        m_existing->setCurrentIndex(int(free - source.branches.begin()));
    }
    m_useExisting->setEnabled(!source.branches.isEmpty());
    if (source.prefersExisting && free != source.branches.end()) {
        m_useExisting->setChecked(true);
        m_useExisting->setFocus();
    } else {
        m_createNew->setChecked(true);
        m_name->setFocus();
        m_name->selectAll();
    }

    for (const QRadioButton *option : {m_useExisting, m_createNew, m_detach}) {
        connect(option, &QRadioButton::toggled, this, &CreateWorktreeDialog::check);
    }
    connect(m_createNew, &QRadioButton::clicked, this, [this] {
        m_name->setFocus();
    });
    connect(m_existing, &QComboBox::currentIndexChanged, this, &CreateWorktreeDialog::check);
    connect(m_name, &QLineEdit::textChanged, this, &CreateWorktreeDialog::check);
    connect(m_folder, &QLineEdit::textEdited, this, [this] {
        m_isFolderChosen = true;
        check();
    });
    connect(browse, &QPushButton::clicked, this, &CreateWorktreeDialog::browse);
    check();
}

QByteArray CreateWorktreeDialog::path() const
{
    return QFile::encodeName(QDir::cleanPath(m_folder->text()));
}

CheckoutTarget CreateWorktreeDialog::target() const
{
    CheckoutTarget target{.commit = m_source.commit};
    if (const std::optional<Ref> branch = existingBranch()) {
        target.commit = branch->commit;
        target.branch = branch->fullName;
    } else if (m_createNew->isChecked()) {
        target.newBranch = newBranch();
        if (m_track && m_track->isChecked()) {
            target.upstream = m_source.remoteBranch->fullName;
        }
    }
    return target;
}

bool CreateWorktreeDialog::opensWorktree() const
{
    return m_open->isChecked();
}

std::optional<Ref> CreateWorktreeDialog::existingBranch() const
{
    return m_useExisting->isChecked() && m_existing->currentIndex() >= 0 ? std::optional(m_existing->currentData().value<Ref>()) : std::nullopt;
}

QString CreateWorktreeDialog::newBranch() const
{
    // Spaces around a pasted name are never meant.
    return m_name->text().trimmed();
}

std::optional<Worktree> CreateWorktreeDialog::userOf(const Ref &branch) const
{
    const auto found = std::ranges::find(m_worktrees, branch.fullName, &Worktree::branch);
    // A bare repository's HEAD doesn't keep a branch from being used.
    return found == m_worktrees.end() || found->isBare ? std::nullopt : std::optional(*found);
}

bool CreateWorktreeDialog::isRegistered(const QString &path) const
{
    const QString wanted = resolved(path);
    return std::ranges::any_of(m_worktrees, [&wanted](const Worktree &worktree) {
        return resolved(QFile::decodeName(worktree.path)) == wanted;
    });
}

QString CreateWorktreeDialog::suggestedFolder() const
{
    QString suffix;
    if (const std::optional<Ref> branch = existingBranch()) {
        suffix = branch->name;
    } else if (m_createNew->isChecked()) {
        suffix = newBranch();
    }
    if (suffix.isEmpty()) {
        suffix = m_source.shortId;
    }
    suffix.replace(QLatin1Char('/'), QLatin1Char('-'));
    const QString path = QDir(m_parentFolder).filePath(m_prefix.isEmpty() ? suffix : m_prefix + QLatin1Char('-') + suffix);
    QString free = path;
    for (int number = 2; exists(free) || isRegistered(free); ++number) {
        free = path + QLatin1Char('-') + QString::number(number);
    }
    return free;
}

QString CreateWorktreeDialog::branchProblem() const
{
    if (const std::optional<Ref> branch = existingBranch()) {
        if (const std::optional<Worktree> user = userOf(*branch)) {
            return i18n("“%1” is already checked out in:\n%2\nGit allows a branch in only one worktree at a time.", branch->name, pathText(user->path));
        }
    } else if (m_createNew->isChecked()) {
        return refNameProblem(Ref::Kind::LocalBranch, newBranch(), m_refs);
    }
    return {};
}

QString CreateWorktreeDialog::folderProblem() const
{
    const QString path = m_folder->text();
    if (path.isEmpty()) {
        return i18n("Enter a folder.");
    }
    if (!QDir::isAbsolutePath(path)) {
        return i18n("Enter the folder’s full path, starting with “/”.");
    }
    if (exists(path) && !QFileInfo(path).isDir()) {
        return i18n("There is already a file with this path.");
    }
    if (exists(path) && !isEmptyFolder(path)) {
        return i18n("This folder already exists and isn’t empty.");
    }
    if (isRegistered(path)) {
        return i18n("The repository still has a worktree registered in this folder, although its files are gone.");
    }
    return {};
}

QString CreateWorktreeDialog::folderHint() const
{
    const auto open = std::ranges::find_if(m_worktrees, &Worktree::isOpen);
    const bool hasFiles = open != m_worktrees.end() && !open->isBare;
    if (hasFiles && resolved(m_folder->text()).startsWith(resolved(m_root) + QLatin1Char('/'))) {
        return i18n("This folder is inside the open worktree. Unless it is ignored, it will be listed there as untracked.");
    }
    return {};
}

void CreateWorktreeDialog::browse()
{
    auto *dialog = new QFileDialog(this, i18nc("@title:window", "Choose Where to Create the Worktree"));
    dialog->setObjectName(QStringLiteral("worktreeFolderDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(QFileDialog::Directory);
    dialog->setOption(QFileDialog::ShowDirsOnly);
    dialog->setDirectory(m_parentFolder);
    connect(dialog, &QFileDialog::fileSelected, this, [this](const QString &folder) {
        m_isFolderChosen = isEmptyFolder(folder);
        if (m_isFolderChosen) {
            m_folder->setText(folder);
        } else {
            // It can only be the folder to put the worktree in.
            m_parentFolder = folder;
        }
        check();
    });
    dialog->open();
}

void CreateWorktreeDialog::explainBranch()
{
    QString state;
    if (m_source.branches.isEmpty()) {
        state = i18n("There is no local branch here.");
    } else {
        const auto branch = m_existing->currentData().value<Ref>();
        if (const std::optional<Worktree> user = userOf(branch)) {
            state = user->isOpen ? i18n("It is in use in the open worktree.") : i18n("It is in use in another worktree.");
        } else if (branch.commit != m_source.commit) {
            state = i18n("It is at a different commit than “%1”, and will stay there.", m_source.name);
        } else {
            state = i18n("Commits you make in the new worktree are added to it.");
        }
    }
    m_existingState->setText(state);
    m_useExisting->setAccessibleDescription(state);
}

void CreateWorktreeDialog::check()
{
    m_existing->setEnabled(m_useExisting->isChecked());
    m_name->setEnabled(m_createNew->isChecked());
    if (m_track) {
        m_track->setEnabled(m_createNew->isChecked());
    }
    explainBranch();
    if (!m_isFolderChosen) {
        m_folder->setText(suggestedFolder());
    }

    const QString branch = branchProblem();
    const QString folder = folderProblem();
    m_accept->setEnabled(branch.isEmpty() && folder.isEmpty());
    // An empty name needs no explanation.
    const bool isNameMissing = m_createNew->isChecked() && newBranch().isEmpty();
    QString text = isNameMissing ? QString() : branch;
    if (text.isEmpty()) {
        text = folder.isEmpty() ? folderHint() : folder;
    }
    m_problem->setText(text);
    (branch.isEmpty() || isNameMissing ? m_folder : m_name)->setAccessibleDescription(text);
}
