#include "app/shortcutsettings.h"

#include "app/settingssync.h"

#include <KConfigGroup>
#include <KSharedConfig>

namespace
{
KConfigGroup settings()
{
    return KSharedConfig::openConfig()->group(QStringLiteral("Shortcuts"));
}
}

ShortcutSettings *ShortcutSettings::instance()
{
    static ShortcutSettings settings;
    return &settings;
}

QList<QKeySequence> ShortcutSettings::shortcuts(const QString &id, const QList<QKeySequence> &defaults)
{
    const KConfigGroup group = settings();
    if (!group.hasKey(id)) {
        return defaults;
    }
    QList<QKeySequence> shortcuts;
    const QStringList stored = group.readEntry(id, QStringList());
    for (const QString &text : stored) {
        if (const auto keys = QKeySequence::fromString(text, QKeySequence::PortableText); !keys.isEmpty()) {
            shortcuts << keys;
        }
    }
    return shortcuts;
}

void ShortcutSettings::save(const Changes &changes)
{
    KConfigGroup group = settings();
    for (const auto &[id, shortcuts] : changes.asKeyValueRange()) {
        if (!shortcuts) {
            group.deleteEntry(id);
            continue;
        }
        QStringList texts;
        for (const QKeySequence &keys : *shortcuts) {
            texts << keys.toString(QKeySequence::PortableText);
        }
        group.writeEntry(id, texts);
    }
    syncSettings(group);
    Q_EMIT changed();
}
