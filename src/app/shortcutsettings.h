#pragma once

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QObject>
#include <QString>

#include <optional>

/// The shortcuts that the user has changed, by command id, kept in the application's configuration. A command that several
/// windows have, such as those of the text viewer, has the same shortcuts in all of them.
class ShortcutSettings : public QObject
{
    Q_OBJECT

public:
    static ShortcutSettings *instance();

    /// The shortcuts that the user gave the command, or else @p defaults. An empty list means that it has none.
    static QList<QKeySequence> shortcuts(const QString &id, const QList<QKeySequence> &defaults);

    /// What to store for some commands. Those without a value go back to their defaults, and so follow them if they change.
    using Changes = QHash<QString, std::optional<QList<QKeySequence>>>;
    void save(const Changes &changes);

Q_SIGNALS:
    /// Every window should apply shortcuts() again.
    void changed();
};
