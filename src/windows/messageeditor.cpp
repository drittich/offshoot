#include "windows/messageeditor.h"

#include <QCryptographicHash>
#include <QTextCursor>

#include <chrono>
#include <utility>

using namespace std::chrono_literals;

namespace
{
const QString newCommit = QStringLiteral("new");
const QString amendPrefix = QStringLiteral("amend ");

/// The text as the editor gives it back.
QString asShown(QString text)
{
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    for (const QChar lineEnd : {QChar(u'\r'), QChar(QChar::LineSeparator), QChar(QChar::ParagraphSeparator)}) {
        text.replace(lineEnd, QLatin1Char('\n'));
    }
    return text.replace(QChar::Nbsp, QLatin1Char(' '));
}

/// The text without the starting message's advice. Other lines that look like comments stay, such as "#12 is fixed".
QString withoutAdvice(const QString &text, const QStringList &advice)
{
    if (advice.isEmpty()) {
        return text;
    }
    QStringList lines = text.split(QLatin1Char('\n'));
    lines.removeIf([&advice](const QString &line) {
        return advice.contains(line);
    });
    return lines.join(QLatin1Char('\n'));
}
}

MessageEditor::MessageEditor(const QString &root, QWidget *parent)
    : QPlainTextEdit(parent)
    , m_root(root)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1s);
    connect(&m_saveTimer, &QTimer::timeout, this, &MessageEditor::keepDraft);
    connect(this, &QPlainTextEdit::textChanged, this, [this] {
        if (m_isFilling) {
            return;
        }
        m_isUnsaved = true;
        // Not restarted by each key, so that long typing without a pause is kept too.
        if (!m_saveTimer.isActive()) {
            m_saveTimer.start();
        }
    });
    write(newCommit, {});
}

MessageEditor::~MessageEditor()
{
    keepDraft();
}

bool MessageEditor::writeNew(const StartingMessage &start)
{
    if (!start.isPrepared) {
        return write(newCommit, start);
    }
    const QByteArray hash = QCryptographicHash::hash(start.text.toUtf8(), QCryptographicHash::Sha256).toHex();
    return write(QStringLiteral("prepared ") + QString::fromLatin1(hash), start);
}

bool MessageEditor::writeAmended(const QString &commit, const QString &message)
{
    return write(amendPrefix + commit, {.text = message, .isPrepared = true});
}

bool MessageEditor::write(const QString &purpose, const StartingMessage &start)
{
    const bool isOther = purpose != m_purpose;
    if (!isOther && toPlainText() != m_filledText) {
        m_start = start; // The user is writing.
        return false;
    }
    keepDraft();
    const bool putAway = isOther && !m_savedText.isEmpty();
    m_purpose = purpose;
    m_start = start;
    // Read again even for the same purpose: a commit that another window started may have used it by now.
    m_savedText = MessageDrafts::find(m_root, purpose);
    const QString text = m_savedText.isEmpty() ? start.text : m_savedText;
    m_isFilling = true;
    if (asShown(text) != toPlainText()) {
        setPlainText(text);
        if (!m_savedText.isEmpty()) {
            moveCursor(QTextCursor::End);
        }
    }
    m_isFilling = false;
    m_filledText = toPlainText();
    return putAway;
}

QString MessageEditor::amendedCommit() const
{
    return m_purpose.startsWith(amendPrefix) ? m_purpose.sliced(amendPrefix.size()) : QString();
}

QString MessageEditor::message() const
{
    // The editor can't give every character back, so an untouched message is taken from where it came.
    return withoutAdvice(isEdited() ? toPlainText() : m_start.text, m_start.advice);
}

bool MessageEditor::isStillTemplate() const
{
    return !m_start.isPrepared && message().trimmed() == withoutAdvice(m_start.text, m_start.advice).trimmed();
}

bool MessageEditor::isEdited() const
{
    return toPlainText() != asShown(m_start.text);
}

QList<MessageDraft> MessageEditor::otherDrafts() const
{
    QList<MessageDraft> drafts = MessageDrafts::list(m_root);
    drafts.removeIf([this](const MessageDraft &draft) {
        return draft.purpose == m_purpose;
    });
    return drafts;
}

void MessageEditor::replaceText(const QString &text)
{
    QTextCursor cursor(document());
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);
    setTextCursor(cursor);
}

void MessageEditor::keepDraft()
{
    m_saveTimer.stop();
    if (!std::exchange(m_isUnsaved, false)) {
        return;
    }
    const QString text = toPlainText();
    if (isEdited() && !text.trimmed().isEmpty()) {
        MessageDrafts::save(m_root, {.purpose = m_purpose, .text = text});
        m_savedText = text;
    } else if (!m_savedText.isEmpty()) {
        MessageDrafts::remove(m_root, {.purpose = m_purpose, .text = m_savedText});
        m_savedText.clear();
    }
}
