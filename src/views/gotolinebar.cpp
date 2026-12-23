#include "views/gotolinebar.h"

#include <KLocalizedString>

#include <QHBoxLayout>
#include <QIntValidator>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>

GoToLineBar::GoToLineBar()
    : m_field(new QLineEdit)
    , m_message(new QLabel)
{
    m_field->setObjectName(QStringLiteral("lineField"));
    m_field->setValidator(new QIntValidator(1, 999'999'999, m_field));
    m_message->setObjectName(QStringLiteral("lineMessage"));
    auto *label = new QLabel(i18nc("@label:textbox", "Go to line:"));
    label->setBuddy(m_field);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->addWidget(label);
    layout->addWidget(m_field);
    layout->addWidget(m_message, 1);

    connect(m_field, &QLineEdit::textEdited, m_message, &QLabel::clear);
    connect(m_field, &QLineEdit::returnPressed, this, [this] {
        Q_EMIT lineChosen(m_field->text().toInt());
    });
}

void GoToLineBar::open()
{
    m_message->clear();
    show();
    m_field->setFocus();
    m_field->selectAll();
}

void GoToLineBar::close()
{
    Q_EMIT closed(); // While the bar still has the focus, so that its owner can take it.
    hide();
}

void GoToLineBar::setMessage(const QString &message)
{
    m_message->setText(message);
}

void GoToLineBar::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
    } else {
        QWidget::keyPressEvent(event);
    }
}
