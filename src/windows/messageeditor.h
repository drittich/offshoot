#pragma once

#include "app/messagedrafts.h"
#include "repository/startingmessage.h"

#include <QPlainTextEdit>
#include <QTimer>

/**
 * The commit message, which it keeps as a draft while it is unfinished.
 *
 * What is written for one purpose never replaces what was written for another: an ordinary commit, amending a certain
 * commit, and a certain message prepared by Git each have a draft of their own.
 */
class MessageEditor : public QPlainTextEdit
{
    Q_OBJECT

public:
    /// Starts with the draft for an ordinary commit. @p root is the working tree's root.
    explicit MessageEditor(const QString &root, QWidget *parent = nullptr);
    ~MessageEditor() override;

    /**
     * Prepares for a commit that starts with this message, or with the draft kept for it. Text being edited for the
     * same purpose stays. Returns whether an unfinished message for another purpose was put away.
     */
    bool writeNew(const StartingMessage &start);
    /// The same for changing the message of @p commit.
    bool writeAmended(const QString &commit, const QString &message);

    /// The commit being amended, or empty.
    QString amendedCommit() const;
    /// The message as it will be committed.
    QString message() const;
    /// Whether the user hasn't added anything to the template yet, or there is no text at all.
    bool isStillTemplate() const;
    /// Whether it differs from the message it started with.
    bool isEdited() const;

    /// The unfinished messages for other purposes.
    QList<MessageDraft> otherDrafts() const;
    /// Puts another text in place of this one, which Undo brings back.
    void replaceText(const QString &text);

    /// Writes the draft now. This happens by itself soon after each change.
    void keepDraft();

private:
    bool write(const QString &purpose, const StartingMessage &start);

    QString m_root;
    QString m_purpose;
    StartingMessage m_start;
    /// What the editor was last filled with, a draft or the starting message.
    QString m_filledText;
    /// The draft as it is stored for this purpose.
    QString m_savedText;
    bool m_isFilling = false;
    bool m_isUnsaved = false;
    QTimer m_saveTimer;
};
