#include "windows/remotedialogs.h"

#include "views/refstree.h"
#include "windows/actiondialogs.h"
#include "windows/actionrunner.h"
#include "windows/mainwindow.h"
#include "windows/windowsizes.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

FetchDialog::FetchDialog(const Remotes &remotes, const Remote *remote, QWidget *parent)
    : QDialog(parent)
    , m_remote(new QComboBox)
    , m_prune(new QCheckBox(i18nc("@option:check", "&Prune: remove remote branches that were deleted on the remote")))
{
    setObjectName(QStringLiteral("fetchDialog"));
    setWindowTitle(i18nc("@title:window", "Fetch"));

    m_remote->setObjectName(QStringLiteral("fetchRemote"));
    // The data is the remote's name, or empty for all.
    m_remote->addItem(i18nc("@item:inlistbox", "All remotes"), QString());
    for (const Remote &each : remotes.all) {
        m_remote->addItem(each.name, each.name);
    }
    m_prune->setObjectName(QStringLiteral("prune"));

    // Start from what Git would do by itself.
    const auto suggestPrune = [this, remotes] {
        const Remote *chosen = remotes.find(m_remote->currentData().toString());
        m_prune->setChecked(chosen ? chosen->prunes : remotes.prunes);
    };
    connect(m_remote, &QComboBox::currentIndexChanged, this, suggestPrune);
    m_remote->setCurrentIndex(remote ? m_remote->findData(remote->name) : 0);
    suggestPrune();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    accept->setText(i18nc("@action:button", "Fetch"));
    accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-pull")));

    auto *form = new QFormLayout;
    form->addRow(i18nc("@label:listbox", "&Remote:"), m_remote);
    form->addRow(QString(), m_prune);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form, 1);
    layout->addWidget(buttons);
    m_remote->setFocus();
}

FetchOptions FetchDialog::options() const
{
    return {.remote = m_remote->currentData().toString(), .prune = m_prune->isChecked()};
}

RemoteDialog::RemoteDialog(const QList<Remote> &others, QWidget *parent)
    : QDialog(parent)
    , m_others(others)
    , m_name(new QLineEdit)
    , m_url(new QLineEdit)
    , m_pushUrl(new QLineEdit)
    , m_problem(new QLabel)
{
    setObjectName(QStringLiteral("remoteDialog"));
    setWindowTitle(i18nc("@title:window", "Add Remote"));

    m_name->setObjectName(QStringLiteral("remoteName"));
    m_url->setObjectName(QStringLiteral("remoteUrl"));
    m_pushUrl->setObjectName(QStringLiteral("remotePushUrl"));
    m_pushUrl->setPlaceholderText(i18nc("@info:placeholder", "Same as above"));

    m_problem->setObjectName(QStringLiteral("remoteProblem"));
    m_problem->setTextFormat(Qt::PlainText);
    m_problem->setWordWrap(true);
    // Room for two lines, so that the dialog doesn't change size while typing.
    m_problem->setMinimumHeight(2 * fontMetrics().lineSpacing());
    m_problem->setAlignment(Qt::AlignTop);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    m_accept->setObjectName(QStringLiteral("acceptButton"));
    m_accept->setText(i18nc("@action:button", "Add"));

    auto *form = new QFormLayout;
    form->addRow(i18nc("@label:textbox", "&Name:"), m_name);
    form->addRow(i18nc("@label:textbox", "&Address:"), m_url);
    form->addRow(i18nc("@label:textbox", "Address for &pushing:"), m_pushUrl);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form, 1);
    layout->addWidget(m_problem);
    layout->addWidget(buttons);
    setMinimumWidth(80 * fontMetrics().averageCharWidth());

    for (const QLineEdit *field : {m_name, m_url, m_pushUrl}) {
        connect(field, &QLineEdit::textChanged, this, &RemoteDialog::check);
    }
    check();
    m_name->setFocus();
}

RemoteDialog::RemoteDialog(const Remote &remote, const QList<Remote> &others, QWidget *parent)
    : RemoteDialog(others, parent)
{
    setWindowTitle(i18nc("@title:window", "Edit Remote “%1”", remote.name));
    m_accept->setText(i18nc("@action:button", "Save"));
    m_name->setText(remote.name);
    m_name->selectAll();
    m_url->setText(editableAddress(remote.urls.value(0)));
    m_pushUrl->setText(editableAddress(remote.pushUrls.value(0)));

    QStringList notes;
    if (const QString url = remote.urls.value(0), pushUrl = remote.pushUrls.value(0); editableAddress(url) != url || editableAddress(pushUrl) != pushUrl) {
        notes << i18n("Git’s configuration contains a password for this remote, which isn’t shown. It is kept until you change the address.");
    }
    if (remote.urls.size() > 1 || remote.pushUrls.size() > 1) {
        notes << i18n("This remote has more addresses, which stay as they are.");
    }
    if (!notes.isEmpty()) {
        auto *note = new QLabel(notes.join(QLatin1Char('\n')));
        note->setObjectName(QStringLiteral("remoteNote"));
        note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);
        static_cast<QVBoxLayout *>(layout())->insertWidget(1, note);
    }
}

RemoteSettings RemoteDialog::settings() const
{
    return {.name = m_name->text().trimmed(), .url = m_url->text().trimmed(), .pushUrl = m_pushUrl->text().trimmed()};
}

QString RemoteDialog::problem() const
{
    const RemoteSettings entered = settings();
    for (const QString &address : {entered.url, entered.pushUrl}) {
        if (editableAddress(address) != address) {
            return i18n("Leave the password out of the address, because Git would store it unencrypted. You will be asked for it when it is needed.");
        }
    }
    if (const QString problem = remoteNameProblem(entered.name, m_others); !problem.isEmpty()) {
        return problem;
    }
    return entered.url.isEmpty() ? i18n("Enter an address.") : QString();
}

void RemoteDialog::check()
{
    const QString text = problem();
    m_accept->setEnabled(text.isEmpty());
    // Empty fields need no explanation.
    const RemoteSettings entered = settings();
    const bool isIncomplete = entered.name.isEmpty() || entered.url.isEmpty();
    const bool hasPassword = editableAddress(entered.url) != entered.url || editableAddress(entered.pushUrl) != entered.pushUrl;
    const bool hasBadName = !entered.name.isEmpty() && !remoteNameProblem(entered.name, m_others).isEmpty();
    m_problem->setText(!isIncomplete || hasPassword || hasBadName ? text : QString());
    m_name->setAccessibleDescription(m_problem->text());
}

RemotesDialog::RemotesDialog(MainWindow *window)
    : QDialog(window)
    , m_window(window)
    , m_list(new QTreeWidget)
    , m_add(new QPushButton(QIcon::fromTheme(QStringLiteral("list-add")), i18nc("@action:button", "&Add…")))
    , m_edit(new QPushButton(QIcon::fromTheme(QStringLiteral("document-edit")), i18nc("@action:button", "&Edit…")))
    , m_remove(new QPushButton(QIcon::fromTheme(QStringLiteral("list-remove")), i18nc("@action:button", "&Remove…")))
{
    setObjectName(QStringLiteral("remotesDialog"));
    setWindowTitle(i18nc("@title:window", "Remotes"));

    m_list->setObjectName(QStringLiteral("remotesList"));
    m_list->setAccessibleName(i18n("Remotes"));
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setHeaderLabels({i18nc("@title:column", "Name"), i18nc("@title:column", "Address")});
    m_list->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

    m_add->setObjectName(QStringLiteral("addRemote"));
    m_edit->setObjectName(QStringLiteral("editRemote"));
    m_remove->setObjectName(QStringLiteral("removeRemote"));

    auto *buttons = new QVBoxLayout;
    for (QPushButton *button : {m_add, m_edit, m_remove}) {
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    buttons->addStretch();
    auto *content = new QHBoxLayout;
    content->addWidget(m_list, 1);
    content->addLayout(buttons);
    auto *close = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(close, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(content, 1);
    layout->addWidget(close);
    resizeToText(this, 80, 16);
    m_list->setFocus();

    connect(m_add, &QPushButton::clicked, this, &RemotesDialog::add);
    connect(m_edit, &QPushButton::clicked, this, [this] {
        edit(*selected());
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        remove(*selected());
    });
    connect(m_list, &QTreeWidget::itemDoubleClicked, m_edit, &QPushButton::click);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &RemotesDialog::updateButtons);
    connect(window->actions(), &ActionRunner::finished, this, &RemotesDialog::updateButtons);
    connect(window, &MainWindow::refreshed, this, &RemotesDialog::load);
    updateButtons();
    load();
}

void RemotesDialog::load()
{
    if (!m_window->repository()) {
        return;
    }
    m_loading = m_window->repository()->loadRemotes([this](const std::expected<Remotes, GitError> &result) {
        if (result) {
            show(*result);
        } else {
            m_window->showError(i18n("The remotes could not be read."), result.error());
        }
    });
}

void RemotesDialog::show(const Remotes &remotes)
{
    const Remote *current = selected();
    if (m_nextSelection.isEmpty() && current) {
        m_nextSelection = current->name;
    }
    m_list->clear();
    m_remotes = remotes;
    for (const Remote &remote : m_remotes.all) {
        QString address = shownAddress(remote.urls.join(QStringLiteral(", ")));
        if (!remote.pushUrls.isEmpty()) {
            address = i18nc("@item address (address for pushing)", "%1 (push: %2)", address, shownAddress(remote.pushUrls.join(QStringLiteral(", "))));
        }
        auto *item = new QTreeWidgetItem(m_list, {remote.name, address});
        item->setToolTip(1, address);
        if (remote.name == m_nextSelection) {
            m_list->setCurrentItem(item);
        }
    }
    if (!m_list->currentItem()) {
        m_list->setCurrentItem(m_list->topLevelItem(0));
    }
    m_nextSelection.clear();
    updateButtons();
}

const Remote *RemotesDialog::selected() const
{
    const QList<QTreeWidgetItem *> items = m_list->selectedItems();
    return items.isEmpty() ? nullptr : m_remotes.find(items.first()->text(0));
}

void RemotesDialog::updateButtons()
{
    const bool canChange = !m_window->actions()->isRunning();
    m_add->setEnabled(canChange);
    m_edit->setEnabled(canChange && selected());
    m_remove->setEnabled(canChange && selected());
}

void RemotesDialog::add()
{
    auto *dialog = new RemoteDialog(m_remotes.all, this);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        const RemoteSettings settings = dialog->settings();
        m_nextSelection = settings.name;
        m_window->actions()->run(i18n("The remote “%1” could not be added.", settings.name), [settings](const Repository &repository, const auto &done) {
            repository.addRemote(settings, done);
        });
        updateButtons();
    });
    openActionDialog(m_window, dialog);
}

void RemotesDialog::edit(const Remote &remote)
{
    // The remote gives up its own name, so the new one can't clash with that.
    QList<Remote> others = m_remotes.all;
    others.removeIf([&remote](const Remote &other) {
        return other.name == remote.name;
    });
    auto *dialog = new RemoteDialog(remote, others, this);
    connect(dialog, &QDialog::accepted, this, [this, dialog, remote] {
        const RemoteSettings settings = dialog->settings();
        m_nextSelection = settings.name;
        m_window->actions()->run(i18n("The remote “%1” could not be changed.", remote.name), [=](const Repository &repository, const auto &done) {
            repository.changeRemote(remote, settings, done);
        });
        updateButtons();
    });
    openActionDialog(m_window, dialog);
}

void RemotesDialog::remove(const Remote &remote)
{
    QStringList lost;
    for (const Ref &ref : m_window->refsTree()->refs().all) {
        if (ref.kind == Ref::Kind::RemoteBranch && ref.name.startsWith(remote.name + QLatin1Char('/'))) {
            lost << ref.name;
        }
    }
    QStringList followers = m_remotes.ofBranch.keys(remote.name);
    followers.sort();

    QString consequences = i18n("Its address (%1) will be forgotten. Nothing changes on the remote itself.", shownAddress(remote.urls.value(0)));
    if (!followers.isEmpty()) {
        consequences += QStringLiteral("\n\n")
            + i18np("This local branch will no longer have an upstream: %2",
                    "These local branches will no longer have an upstream: %2",
                    followers.size(),
                    followers.join(QStringLiteral(", ")));
    }
    if (!lost.isEmpty()) {
        consequences += QStringLiteral("\n\n")
            + i18np("This remote branch will be removed from here:", "These %1 remote branches will be removed from here:", lost.size());
    }
    confirmAction(m_window,
                  {
                      .question = i18n("Remove the remote “%1”?", remote.name),
                      .consequences = consequences,
                      .items = lost,
                      .button = i18nc("@action:button", "Remove"),
                      .icon = QStringLiteral("list-remove"),
                  },
                  [window = m_window, dialog = QPointer(this), remote] {
                      const QString failure = i18n("The remote “%1” could not be removed.", remote.name);
                      window->actions()->run(failure, [remote](const Repository &repository, const auto &done) {
                          repository.removeRemote(remote, done);
                      });
                      if (dialog) {
                          dialog->updateButtons();
                      }
                  });
}
