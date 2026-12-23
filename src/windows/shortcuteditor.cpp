#include "windows/shortcuteditor.h"

#include <KKeySequenceWidget>
#include <KLocalizedString>
#include <KMessageWidget>

#include <QAction>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSet>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
enum Column {
    CommandColumn,
    ShortcutColumn,
    DefaultColumn,
};

QString keysText(const QList<QKeySequence> &shortcuts)
{
    QStringList texts;
    for (const QKeySequence &keys : shortcuts) {
        texts << keys.toString(QKeySequence::NativeText);
    }
    return texts.join(QStringLiteral(", "));
}
}

ShortcutEditor::ShortcutEditor(const QList<ShortcutEntry> &entries, QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit)
    , m_list(new QTreeWidget)
    , m_fields{new KKeySequenceWidget, new KKeySequenceWidget}
    , m_useDefault(new QPushButton(i18nc("@action:button", "Use &Default")))
    , m_message(new KMessageWidget)
    , m_resolve(new QAction(this))
{
    m_search->setObjectName(QStringLiteral("shortcutSearch"));
    m_search->setPlaceholderText(i18n("Search commands and keys"));
    m_search->setAccessibleName(i18n("Search commands and keys"));
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);

    m_list->setObjectName(QStringLiteral("shortcutList"));
    m_list->setAccessibleName(i18n("Commands and their shortcuts"));
    m_list->setHeaderLabels({i18nc("@title:column", "Command"), i18nc("@title:column", "Shortcut"), i18nc("@title:column", "Default")});
    m_list->setUniformRowHeights(true);
    m_list->installEventFilter(this);
    QHash<QString, QTreeWidgetItem *> groups;
    for (const ShortcutEntry &entry : entries) {
        QTreeWidgetItem *&group = groups[entry.group];
        if (!group) {
            group = new QTreeWidgetItem(m_list, {entry.group});
            group->setFirstColumnSpanned(true);
            group->setExpanded(true);
            group->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        }
        auto *item = new QTreeWidgetItem(group, {entry.text, {}, keysText(entry.defaults)});
        m_rows.append({entry, item});
    }
    m_list->resizeColumnToContents(CommandColumn);
    // Room for a warning and for other keys than the usual ones.
    m_list->setColumnWidth(ShortcutColumn, 25 * fontMetrics().averageCharWidth());

    m_fields[0]->setObjectName(QStringLiteral("shortcut"));
    m_fields[1]->setObjectName(QStringLiteral("alternativeShortcut"));
    auto *fields = new QHBoxLayout;
    const QStringList labels{i18nc("@label:textbox", "&Shortcut:"), i18nc("@label:textbox", "&Alternative:")};
    for (qsizetype i = 0; i < labels.size(); ++i) {
        KKeySequenceWidget *field = m_fields[i];
        // Several keys in a row can't have one meaning in a panel and another in its window.
        field->setMultiKeyShortcutsAllowed(false);
        field->setPatterns(KKeySequenceRecorder::ModifierAndKey | KKeySequenceRecorder::Key);
        // It would not tell panels apart.
        field->setCheckForConflictsAgainst(KKeySequenceWidget::None);
        connect(field, &KKeySequenceWidget::keySequenceChanged, this, &ShortcutEditor::takeRecorded);
        auto *label = new QLabel(labels[i]);
        label->setBuddy(field);
        fields->addWidget(label);
        fields->addWidget(field);
    }
    m_useDefault->setObjectName(QStringLiteral("useDefault"));
    m_useDefault->setAutoDefault(false);
    fields->addStretch();
    fields->addWidget(m_useDefault);

    m_message->setObjectName(QStringLiteral("shortcutClash"));
    m_message->setMessageType(KMessageWidget::Warning);
    m_message->setTextFormat(Qt::PlainText);
    m_message->setWordWrap(true);
    m_message->setCloseButtonVisible(false);
    m_message->addAction(m_resolve);
    m_message->hide();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->addWidget(m_search);
    layout->addWidget(m_list, 1);
    layout->addLayout(fields);
    layout->addWidget(m_message);
    setFocusProxy(m_search);

    connect(m_search, &QLineEdit::textChanged, this, &ShortcutEditor::filter);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &ShortcutEditor::showCurrent);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (currentRow() >= 0) {
            m_fields[0]->captureKeySequence();
        }
    });
    connect(m_useDefault, &QPushButton::clicked, this, [this] {
        setShortcuts(currentRow(), m_rows[currentRow()].entry.defaults);
    });
    connect(m_resolve, &QAction::triggered, this, [this] {
        const Clash clash = m_clashes.first();
        QList<QKeySequence> shortcuts = m_rows[clash.other].entry.shortcuts;
        shortcuts.removeAll(clash.keys);
        setShortcuts(clash.other, shortcuts);
    });
    update();
    if (!m_rows.isEmpty()) {
        m_list->setCurrentItem(m_rows.first().item);
    }
}

bool ShortcutEditor::hasClash() const
{
    return !m_clashes.isEmpty();
}

ShortcutSettings::Changes ShortcutEditor::changes() const
{
    ShortcutSettings::Changes changes;
    for (const Row &row : m_rows) {
        const ShortcutEntry &entry = row.entry;
        changes.insert(entry.id, entry.shortcuts == entry.defaults ? std::nullopt : std::optional(entry.shortcuts));
    }
    return changes;
}

void ShortcutEditor::restoreDefaults()
{
    for (Row &row : m_rows) {
        row.entry.shortcuts = row.entry.defaults;
    }
    update();
    showCurrent();
}

bool ShortcutEditor::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::KeyPress) {
        return false;
    }
    const int key = static_cast<QKeyEvent *>(event)->key();
    const bool isEnter = key == Qt::Key_Return || key == Qt::Key_Enter;
    // Enter would otherwise close the dialog.
    if (watched == m_search && (isEnter || key == Qt::Key_Down)) {
        m_list->setFocus(Qt::ShortcutFocusReason);
        return true;
    }
    if (watched == m_list && isEnter) {
        if (currentRow() >= 0) {
            m_fields[0]->captureKeySequence();
        }
        return true;
    }
    return false;
}

void ShortcutEditor::filter()
{
    const QString text = m_search->text().trimmed();
    QTreeWidgetItem *first = nullptr;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *group = m_list->topLevelItem(i);
        const bool groupMatches = group->text(CommandColumn).contains(text, Qt::CaseInsensitive);
        bool isShown = false;
        for (int j = 0; j < group->childCount(); ++j) {
            QTreeWidgetItem *item = group->child(j);
            const bool matches = groupMatches || item->text(CommandColumn).contains(text, Qt::CaseInsensitive)
                || item->text(ShortcutColumn).contains(text, Qt::CaseInsensitive);
            item->setHidden(!matches);
            isShown = isShown || matches;
            if (matches && !first) {
                first = item;
            }
        }
        group->setHidden(!isShown);
    }
    if (const QTreeWidgetItem *current = m_list->currentItem(); !current || current->isHidden() || (current->parent() && current->parent()->isHidden())) {
        m_list->setCurrentItem(first);
    }
}

int ShortcutEditor::currentRow() const
{
    const auto found = std::ranges::find(m_rows, m_list->currentItem(), &Row::item);
    return found == m_rows.end() ? -1 : int(found - m_rows.begin());
}

void ShortcutEditor::showCurrent()
{
    const QScopedValueRollback showing(m_isShowing, true);
    const int row = currentRow();
    const QList<QKeySequence> shortcuts = row < 0 ? QList<QKeySequence>() : m_rows[row].entry.shortcuts;
    for (std::size_t i = 0; i < m_fields.size(); ++i) {
        m_fields[i]->setKeySequence(shortcuts.value(qsizetype(i)));
        m_fields[i]->setEnabled(row >= 0);
    }
    m_useDefault->setEnabled(row >= 0 && shortcuts != m_rows[row].entry.defaults);
}

void ShortcutEditor::takeRecorded()
{
    if (m_isShowing || currentRow() < 0) {
        return;
    }
    QList<QKeySequence> shortcuts;
    for (const KKeySequenceWidget *field : m_fields) {
        if (const QKeySequence keys = field->keySequence(); !keys.isEmpty() && !shortcuts.contains(keys)) {
            shortcuts << keys;
        }
    }
    setShortcuts(currentRow(), shortcuts);
}

void ShortcutEditor::setShortcuts(int row, const QList<QKeySequence> &shortcuts)
{
    m_rows[row].entry.shortcuts = shortcuts;
    update();
    showCurrent();
}

QList<ShortcutEditor::Clash> ShortcutEditor::clashes() const
{
    QList<Clash> found;
    QHash<std::pair<QString, QKeySequence>, int> users;
    for (int row = 0; row < m_rows.size(); ++row) {
        const ShortcutEntry &entry = m_rows[row].entry;
        for (const QKeySequence &keys : entry.shortcuts) {
            for (const QString &scope : entry.scopes) {
                const auto other = users.constFind({scope, keys});
                if (other == users.constEnd()) {
                    users.insert({scope, keys}, row);
                } else if (*other != row) {
                    found.append({.row = row, .other = *other, .keys = keys});
                    break; // Once is enough, in however many places they meet.
                }
            }
        }
    }
    return found;
}

void ShortcutEditor::update()
{
    m_clashes = clashes();
    // The one that the user is looking at comes first, with the other command as the one to take the key from.
    const int current = currentRow();
    std::ranges::stable_partition(m_clashes, [current](const Clash &clash) {
        return clash.row == current || clash.other == current;
    });
    if (!m_clashes.isEmpty() && m_clashes.first().other == current) {
        std::swap(m_clashes.first().row, m_clashes.first().other);
    }

    QSet<int> clashing;
    for (const Clash &clash : std::as_const(m_clashes)) {
        clashing << clash.row << clash.other;
    }
    for (int row = 0; row < m_rows.size(); ++row) {
        const auto &[entry, item] = m_rows[row];
        item->setText(ShortcutColumn, keysText(entry.shortcuts));
        item->setIcon(ShortcutColumn, clashing.contains(row) ? QIcon::fromTheme(QStringLiteral("dialog-warning")) : QIcon());
        QFont font = m_list->font();
        font.setBold(entry.shortcuts != entry.defaults);
        item->setFont(ShortcutColumn, font);
    }

    m_message->setVisible(hasClash());
    if (hasClash()) {
        const Clash &clash = m_clashes.first();
        const ShortcutEntry &one = m_rows[clash.row].entry;
        const ShortcutEntry &other = m_rows[clash.other].entry;
        const QString keys = clash.keys.toString(QKeySequence::NativeText);
        m_message->setText(i18nc("@info keys, then two commands, each with its place",
                                 "%1 is used by both “%2” (%3) and “%4” (%5), which work in the same place.",
                                 keys,
                                 one.text,
                                 one.group,
                                 other.text,
                                 other.group));
        QString text = i18nc("@action:button", "Remove from “%1”", other.text);
        m_resolve->setText(text.replace(QLatin1Char('&'), QLatin1String("&&")));
    }
    Q_EMIT changed();
}
