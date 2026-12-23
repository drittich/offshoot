#pragma once

#include <QString>
#include <QStringList>

/// The text that a new commit's message starts with.
struct StartingMessage {
    /// Empty if there is neither a template nor a prepared message.
    QString text = {};
    /// Lines of it that are advice for the author. Git would remove them from a message written in an editor.
    QStringList advice = {};
    /// Git prepared it for this very commit, such as for a merge, so it can be used as it is. A template can't.
    bool isPrepared = false;
};
