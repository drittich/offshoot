#include "windows/checkoutdialogs.h"

#include <KLocalizedString>

#include <QApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
/// The OK and Cancel buttons, with OK saying what it does.
QDialogButtonBox *createButtons(QDialog *dialog)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    accept->setText(i18nc("@action:button", "Check Out"));
    accept->setIcon(QIcon::fromTheme(QStringLiteral("vcs-branch")));
    return buttons;
}

QLabel *createText(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

/// Adds an option with an explanation below it.
QRadioButton *addOption(QVBoxLayout *layout, const QString &name, const QString &text, const QString &explanation)
{
    auto *option = new QRadioButton(text);
    option->setObjectName(name);
    option->setAccessibleDescription(explanation);
    QLabel *label = createText(explanation);
    label->setIndent(option->style()->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth) + option->style()->pixelMetric(QStyle::PM_RadioButtonLabelSpacing));
    layout->addWidget(option);
    layout->addWidget(label);
    return option;
}
}

LocalChangesDialog::LocalChangesDialog(const QString &target, qsizetype fileCount, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("localChangesDialog"));
    setWindowTitle(i18nc("@title:window", "Check Out “%1”", target));

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(createText(i18np("%1 file has uncommitted changes. What should happen to them?",
                                       "%1 files have uncommitted changes. What should happen to them?",
                                       fileCount)));
    m_keep = addOption(layout,
                       QStringLiteral("keepChanges"),
                       i18nc("@option:radio", "&Keep them"),
                       i18n("They stay in your files. If the checkout would overwrite any of them, it stops and changes nothing."));
    m_stash = addOption(layout,
                        QStringLiteral("stashChanges"),
                        i18nc("@option:radio", "&Stash them"),
                        i18n("They are put aside as a new stash, which you can apply later. Untracked files stay where they are."));
    m_discard = addOption(layout,
                          QStringLiteral("discardChanges"),
                          i18nc("@option:radio", "&Discard them"),
                          i18n("They are lost for good. You will see the files and be asked again first. Untracked files stay where they are."));
    layout->addWidget(createButtons(this));
    setMinimumWidth(70 * fontMetrics().averageCharWidth());
    m_keep->setChecked(true);
    m_keep->setFocus();
}

LocalChangesDialog::Choice LocalChangesDialog::choice() const
{
    return m_discard->isChecked() ? Choice::Discard : m_stash->isChecked() ? Choice::Stash : Choice::Keep;
}

CheckoutDialog::CheckoutDialog(const QList<Ref> &refs, QWidget *parent)
    : QDialog(parent)
    , m_search(new QLineEdit)
    , m_list(new QListWidget)
{
    setObjectName(QStringLiteral("checkoutDialog"));
    setWindowTitle(i18nc("@title:window", "Check Out Branch"));

    m_search->setObjectName(QStringLiteral("branchSearch"));
    m_search->setPlaceholderText(i18n("Search branches"));
    m_search->setAccessibleName(i18n("Search branches"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);

    m_list->setObjectName(QStringLiteral("branchList"));
    m_list->setAccessibleName(i18n("Branches"));
    m_list->setUniformItemSizes(true);
    for (const Ref &ref : refs) {
        if (ref.kind != Ref::Kind::LocalBranch && ref.kind != Ref::Kind::RemoteBranch) {
            continue;
        }
        const bool isRemote = ref.kind == Ref::Kind::RemoteBranch;
        auto *item = new QListWidgetItem(QIcon::fromTheme(isRemote ? QStringLiteral("folder-remote") : QStringLiteral("vcs-branch")), ref.name, m_list);
        item->setData(Qt::UserRole, QVariant::fromValue(ref));
        if (ref.isCurrent) {
            item->setText(i18nc("@item branch", "%1 (current)", ref.name));
            item->setFlags(Qt::NoItemFlags);
        }
    }

    QDialogButtonBox *buttons = createButtons(this);
    m_accept = buttons->button(QDialogButtonBox::Ok);
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_search);
    layout->addWidget(m_list, 1);
    layout->addWidget(buttons);
    resize(70 * fontMetrics().averageCharWidth(), 25 * fontMetrics().lineSpacing());

    connect(m_search, &QLineEdit::textChanged, this, &CheckoutDialog::search);
    connect(m_list, &QListWidget::currentItemChanged, this, [this] {
        m_accept->setEnabled(branch().has_value());
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this] {
        if (branch()) {
            accept();
        }
    });
    search({});
    m_search->setFocus();
}

std::optional<Ref> CheckoutDialog::branch() const
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item || item->isHidden() || !(item->flags() & Qt::ItemIsEnabled)) {
        return {};
    }
    return item->data(Qt::UserRole).value<Ref>();
}

void CheckoutDialog::search(const QString &text)
{
    const QString wanted = text.trimmed();
    QListWidgetItem *best = nullptr;
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem *item = m_list->item(row);
        const QString name = item->data(Qt::UserRole).value<Ref>().name;
        item->setHidden(!name.contains(wanted, Qt::CaseInsensitive));
        // The first match, unless another is exactly what was typed.
        if (!item->isHidden() && (item->flags() & Qt::ItemIsEnabled) && (!best || name == wanted)) {
            best = item;
        }
    }
    m_list->setCurrentItem(best);
    m_accept->setEnabled(branch().has_value());
}

bool CheckoutDialog::eventFilter(QObject *watched, QEvent *event)
{
    // The list can be walked through without leaving the search field.
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
            QApplication::sendEvent(m_list, event);
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

RemoteBranchDialog::RemoteBranchDialog(const Ref &remoteBranch, const QString &localName, const QList<Ref> &refs, QWidget *parent)
    : RefNameDialog(Ref::Kind::LocalBranch, refs, parent)
{
    setObjectName(QStringLiteral("remoteBranchDialog"));
    setWindowTitle(i18nc("@title:window", "Check Out “%1”", remoteBranch.name));
    setAcceptText(i18nc("@action:button", "Check Out"), QStringLiteral("vcs-branch"));

    const auto existing = std::ranges::find_if(refs, [&localName](const Ref &ref) {
        return ref.kind == Ref::Kind::LocalBranch && ref.name == localName;
    });
    if (existing == refs.end()) {
        form()->insertRow(0, createText(i18n("This creates a local branch that tracks “%1”.", remoteBranch.name)));
        setName(localName);
        return;
    }

    m_existing = *existing;
    QString state;
    if (existing->commit == remoteBranch.commit) {
        state = i18n("It is at the same commit as “%1”.", remoteBranch.name);
    } else if (existing->upstream.name == remoteBranch.name) {
        state = i18n("It is %1 ahead of and %2 behind “%3”, and will stay there.", existing->upstream.ahead, existing->upstream.behind, remoteBranch.name);
    } else {
        state = i18n("It is at a different commit than “%1”, and will stay there.", remoteBranch.name);
    }
    if (existing->isCurrent) {
        state.prepend(i18n("It is already checked out.") + QLatin1Char(' '));
    }

    auto *options = new QVBoxLayout;
    options->addWidget(createText(i18n("There already is a local branch called “%1”.", localName)));
    m_useExisting = addOption(options, QStringLiteral("useExisting"), i18nc("@option:radio", "Check out the &existing branch"), state);
    QRadioButton *createAnother = addOption(options,
                                            QStringLiteral("createAnother"),
                                            i18nc("@option:radio", "&Create another branch"),
                                            i18n("It tracks “%1” and starts at the same commit.", remoteBranch.name));
    form()->insertRow(0, options);
    connect(m_useExisting, &QRadioButton::toggled, this, [this](bool use) {
        setNameNeeded(!use);
    });
    m_useExisting->setEnabled(!existing->isCurrent);
    (existing->isCurrent ? createAnother : m_useExisting)->setChecked(true);
    if (!existing->isCurrent) {
        m_useExisting->setFocus();
    }
}

std::optional<Ref> RemoteBranchDialog::existingBranch() const
{
    return m_useExisting && m_useExisting->isChecked() ? m_existing : std::nullopt;
}
