#include "views/findbar.h"

#include <KLocalizedString>

#include <QHBoxLayout>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QToolButton>

FindBar::FindBar(QPlainTextEdit *view)
    : m_view(view)
    , m_field(new QLineEdit)
    , m_message(new QLabel)
{
    m_field->setObjectName(QStringLiteral("findField"));
    m_field->setAccessibleName(i18n("Find"));
    m_field->setPlaceholderText(i18nc("@info:placeholder", "Find…"));
    m_field->setClearButtonEnabled(true);
    m_message->setObjectName(QStringLiteral("findMessage"));

    const auto button = [this](const QString &name, const QString &icon, const QString &text, auto &&run) {
        auto *created = new QToolButton;
        created->setObjectName(name);
        created->setIcon(QIcon::fromTheme(icon));
        created->setAutoRaise(true);
        created->setToolTip(text);
        created->setAccessibleName(text);
        connect(created, &QToolButton::clicked, this, run);
        return created;
    };
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->addWidget(m_field, 1);
    layout->addWidget(button(QStringLiteral("findPrevious"), QStringLiteral("go-up"), i18nc("@info:tooltip", "Find Previous"), &FindBar::findPrevious));
    layout->addWidget(button(QStringLiteral("findNext"), QStringLiteral("go-down"), i18nc("@info:tooltip", "Find Next"), &FindBar::findNext));
    layout->addWidget(m_message, 1);
    layout->addWidget(button(QStringLiteral("closeFind"), QStringLiteral("dialog-close"), i18nc("@info:tooltip", "Close"), &FindBar::close));

    connect(m_field, &QLineEdit::textEdited, this, [this] {
        // A match that still fits stays selected while more of it is typed.
        QTextCursor from = m_view->textCursor();
        from.setPosition(from.selectionStart());
        find(from, {});
    });
    connect(m_field, &QLineEdit::returnPressed, this, &FindBar::findNext);
}

void FindBar::open()
{
    const QTextCursor cursor = m_view->textCursor();
    if (cursor.hasSelection() && m_view->document()->findBlock(cursor.selectionStart()) == m_view->document()->findBlock(cursor.selectionEnd())) {
        m_field->setText(cursor.selectedText());
    }
    m_message->clear();
    show();
    m_field->setFocus();
    m_field->selectAll();
}

void FindBar::close()
{
    Q_EMIT closed(); // While the bar still has the focus, so that its owner can take it.
    hide();
}

bool FindBar::hasSearch() const
{
    return !m_field->text().isEmpty();
}

void FindBar::findNext()
{
    find(m_view->textCursor(), {});
}

void FindBar::findPrevious()
{
    find(m_view->textCursor(), QTextDocument::FindBackward);
}

void FindBar::find(const QTextCursor &from, QTextDocument::FindFlags flags)
{
    m_message->clear();
    if (!hasSearch()) {
        return;
    }
    const QTextDocument *document = m_view->document();
    QTextCursor match = document->find(m_field->text(), from, flags);
    if (match.isNull()) {
        const bool backward = flags.testFlag(QTextDocument::FindBackward);
        QTextCursor start(m_view->document());
        start.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
        match = document->find(m_field->text(), start, flags);
        m_message->setText(match.isNull() ? i18n("Not found")
                               : backward ? i18n("Continued from the bottom")
                                          : i18n("Continued from the top"));
    }
    if (match.isNull()) {
        show(); // Otherwise nothing would tell the user.
        return;
    }
    m_view->setTextCursor(match);
}

void FindBar::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
    } else {
        QWidget::keyPressEvent(event);
    }
}
