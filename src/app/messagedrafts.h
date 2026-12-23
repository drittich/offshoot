#pragma once

#include <QList>
#include <QString>

/// A commit message that was written but not committed yet.
struct MessageDraft {
    /// What it is for. There is one draft for each purpose: see MessageEditor.
    QString purpose;
    QString text;

    bool operator==(const MessageDraft &) const = default;
};

/// The unfinished commit messages, kept in the application's configuration for each working tree. They are written at
/// once, so that they also survive a crash.
namespace MessageDrafts
{
/// The latest first. @p root is the working tree's root.
QList<MessageDraft> list(const QString &root);
/// The text for this purpose, or empty.
QString find(const QString &root, const QString &purpose);

/// Replaces the draft for the same purpose. Beyond a small number, the oldest ones are dropped.
void save(const QString &root, const MessageDraft &draft);
/// Forgets a draft, unless it has changed since.
void remove(const QString &root, const MessageDraft &draft);
/// Forgets a text, whatever it was for.
void removeText(const QString &root, const QString &text);
}
