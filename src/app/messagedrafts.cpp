#include "app/messagedrafts.h"

#include "app/settingssync.h"

#include <KConfigGroup>
#include <KSharedConfig>

namespace
{
constexpr char purposesKey[] = "Purposes";
constexpr char textsKey[] = "Texts";
constexpr qsizetype maximumDrafts = 10;

/// The stored drafts, including what another running instance has written since.
KConfigGroup settings(const QString &root)
{
    const KSharedConfig::Ptr config = KSharedConfig::openConfig();
    config->reparseConfiguration();
    return config->group(QStringLiteral("Unfinished Commit Messages")).group(root);
}

QList<MessageDraft> read(const KConfigGroup &group)
{
    const QStringList purposes = group.readEntry(purposesKey, QStringList());
    const QStringList texts = group.readEntry(textsKey, QStringList());
    QList<MessageDraft> drafts;
    for (qsizetype i = 0; i < qMin(purposes.size(), texts.size()); ++i) {
        drafts.append({.purpose = purposes[i], .text = texts[i]});
    }
    return drafts;
}

void write(KConfigGroup group, const QList<MessageDraft> &drafts)
{
    if (drafts == read(group)) {
        return;
    }
    if (drafts.isEmpty()) {
        group.deleteGroup();
    } else {
        QStringList purposes;
        QStringList texts;
        for (const MessageDraft &draft : drafts) {
            purposes << draft.purpose;
            texts << draft.text;
        }
        group.writeEntry(purposesKey, purposes);
        group.writeEntry(textsKey, texts);
    }
    syncSettings(group);
}
}

QList<MessageDraft> MessageDrafts::list(const QString &root)
{
    return read(settings(root));
}

QString MessageDrafts::find(const QString &root, const QString &purpose)
{
    const QList<MessageDraft> drafts = list(root);
    for (const MessageDraft &draft : drafts) {
        if (draft.purpose == purpose) {
            return draft.text;
        }
    }
    return {};
}

void MessageDrafts::save(const QString &root, const MessageDraft &draft)
{
    const KConfigGroup group = settings(root);
    QList<MessageDraft> drafts = read(group);
    drafts.removeIf([&draft](const MessageDraft &other) {
        return other.purpose == draft.purpose;
    });
    drafts.prepend(draft);
    write(group, drafts.first(qMin(drafts.size(), maximumDrafts)));
}

void MessageDrafts::remove(const QString &root, const MessageDraft &draft)
{
    const KConfigGroup group = settings(root);
    QList<MessageDraft> drafts = read(group);
    drafts.removeAll(draft);
    write(group, drafts);
}

void MessageDrafts::removeText(const QString &root, const QString &text)
{
    const KConfigGroup group = settings(root);
    QList<MessageDraft> drafts = read(group);
    drafts.removeIf([&text](const MessageDraft &draft) {
        return draft.text == text;
    });
    write(group, drafts);
}
