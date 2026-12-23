#pragma once

#include <QString>
#include <QStringList>

/// The text that the user's configuration puts in the message of a new commit.
struct CommitTemplate {
    /// Empty if there is no template.
    QString text;
    /// Lines of it that are advice for the author. Git would remove them from a message written in an editor.
    QStringList advice;
};
