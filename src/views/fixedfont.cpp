#include "views/fixedfont.h"

#include <QEvent>
#include <QFontDatabase>
#include <QWidget>

namespace
{
class FixedFont : public QObject
{
public:
    explicit FixedFont(QWidget *widget)
        : QObject(widget)
        , m_widget(widget)
    {
        update();
        widget->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_widget && event->type() == QEvent::ApplicationFontChange) {
            update();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void update()
    {
        m_widget->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    }

    QWidget *m_widget;
};
}

void useFixedFont(QWidget *widget)
{
    new FixedFont(widget);
}
