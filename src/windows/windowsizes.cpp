#include "windows/windowsizes.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QDialog>
#include <QEvent>
#include <QLayout>
#include <QScreen>
#include <QSplitter>

namespace
{
class ContentsKeeper : public QObject
{
public:
    explicit ContentsKeeper(QDialog *dialog)
        : QObject(dialog)
        , m_dialog(dialog)
    {
        dialog->installEventFilter(this);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const bool isChange = event->type() == QEvent::Show || event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest;
        if (watched == m_dialog && isChange) {
            update();
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void update()
    {
        const QLayout *layout = m_dialog->layout();
        if (!layout || !layout->hasHeightForWidth()) {
            return;
        }
        const int height = qMin(layout->totalMinimumHeightForWidth(m_dialog->width()), m_dialog->screen()->availableGeometry().height());
        if (height != m_dialog->minimumHeight()) {
            m_dialog->setMinimumHeight(height);
        }
    }

    QDialog *m_dialog;
};
}

void resizeToText(QWidget *window, int characters, int lines)
{
    window->ensurePolished();
    const QFontMetrics metrics = window->fontMetrics();
    const QSize size(characters * metrics.averageCharWidth(), lines * metrics.lineSpacing());
    window->resize(size.boundedTo(window->screen()->availableSize()));
}

int textWidth(const QWidget *widget, int characters)
{
    return characters * widget->fontMetrics().averageCharWidth();
}

int textHeight(const QWidget *widget, int lines)
{
    return lines * widget->fontMetrics().lineSpacing();
}

void rememberDetailSplitter(QSplitter *splitter, const char *setting)
{
    KConfigGroup settings = KSharedConfig::openConfig()->group(QStringLiteral("Layout"));
    splitter->setSizes({textWidth(splitter, 31), textWidth(splitter, 75)});
    splitter->restoreState(settings.readEntry(setting, QByteArray()));
    QObject::connect(splitter, &QSplitter::splitterMoved, splitter, [splitter, settings, setting]() mutable {
        settings.writeEntry(setting, splitter->saveState());
    });
}

void keepContentsVisible(QDialog *dialog)
{
    new ContentsKeeper(dialog);
}
