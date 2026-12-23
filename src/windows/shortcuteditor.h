#pragma once

#include "app/shortcutsettings.h"

#include <QKeySequence>
#include <QList>
#include <QStringList>
#include <QWidget>

#include <array>

class KKeySequenceWidget;
class KMessageWidget;
class QAction;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/// A command as the shortcut editor shows it.
struct ShortcutEntry {
    QString id;
    QString text;
    /// The heading it is listed under.
    QString group;
    QList<QKeySequence> defaults;
    QList<QKeySequence> shortcuts;
    /// The windows and panels in which the shortcuts work. Two commands clash if they have a shortcut and one of these in common.
    /// A panel is a place of its own: there, its keys win over the same ones of the window.
    QStringList scopes;
};

/**
 * Lists commands and lets the user give each of them a shortcut and an alternative.
 *
 * Nothing takes effect until the owner stores changes(). If two commands in the same place have the same key, a message says so.
 */
class ShortcutEditor : public QWidget
{
    Q_OBJECT

public:
    explicit ShortcutEditor(const QList<ShortcutEntry> &entries, QWidget *parent = nullptr);

    bool hasClash() const;
    ShortcutSettings::Changes changes() const;
    void restoreDefaults();

Q_SIGNALS:
    void changed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Row {
        ShortcutEntry entry;
        QTreeWidgetItem *item;
    };
    struct Clash {
        int row;
        int other;
        QKeySequence keys;
    };

    void filter();
    /// The position in m_rows of the selected command, or -1.
    int currentRow() const;
    void showCurrent();
    void takeRecorded();
    void setShortcuts(int row, const QList<QKeySequence> &shortcuts);
    /// Shows every row's keys, marks those that clash and explains the clash that matters most to the user.
    void update();
    QList<Clash> clashes() const;

    QList<Row> m_rows;
    QLineEdit *m_search;
    QTreeWidget *m_list;
    /// The shortcut and the alternative.
    std::array<KKeySequenceWidget *, 2> m_fields;
    QPushButton *m_useDefault;
    KMessageWidget *m_message;
    QAction *m_resolve;
    QList<Clash> m_clashes;
    bool m_isShowing = false;
};
