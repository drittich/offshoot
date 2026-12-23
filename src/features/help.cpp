#include "features/features.h"

#include "app/commandregistry.h"
#include "app/updater.h"
#include "windows/mainwindow.h"

#include <KAboutApplicationDialog>
#include <KAboutData>
#include <KLocalizedString>
#include <KMessageWidget>

#include <QAction>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QProcess>
#include <QTimer>

#include <chrono>

using namespace std::chrono_literals;

namespace
{
/// The notice above the panels that tells of an update and follows its installation.
class UpdateNotice : public KMessageWidget
{
public:
    explicit UpdateNotice(MainWindow *window)
        : m_window(window)
        , m_updater(new Updater(this))
        , m_program(QCoreApplication::applicationFilePath())
    {
        setObjectName(QStringLiteral("updateNotice"));
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setPosition(KMessageWidget::Header);
        hide();
        connect(m_updater, &Updater::available, this, &UpdateNotice::offer);
        connect(m_updater, &Updater::upToDate, this, [this] {
            if (m_wasAsked) {
                say(Positive, i18n("%1 %2 is the latest version.", appName(), currentVersion()));
            }
        });
        connect(m_updater, &Updater::checkFailed, this, [this](const QString &reason) {
            if (m_wasAsked) {
                say(Warning, i18n("Updates could not be looked for: %1", reason));
            }
        });
        connect(m_updater, &Updater::downloading, this, [this](int percent) {
            setText(i18n("Downloading %1 %2: %3%", appName(), m_release.version.toString(), percent));
        });
        connect(m_updater, &Updater::installing, this, [this] {
            setText(i18n("Installing %1 %2…", appName(), m_release.version.toString()));
        });
        connect(m_updater, &Updater::cancelled, this, [this] {
            offer(m_release);
        });
        connect(m_updater, &Updater::installed, this, [this] {
            say(Positive, i18n("%1 %2 is installed. It will be used after a restart.", appName(), m_release.version.toString()));
            addButton(QStringLiteral("restartButton"), i18nc("@action:button", "Restart Now"), QStringLiteral("system-reboot"), [this] {
                const QString program = m_program;
                if (m_window->close()) { // It refuses while a change is running.
                    QProcess::startDetached(program, {});
                }
            });
        });
        connect(m_updater, &Updater::installFailed, this, [this](const QString &reason) {
            say(Error, i18n("%1 %2 could not be installed.", appName(), m_release.version.toString()) + QLatin1Char('\n') + reason);
            addPageButton();
        });
    }

    /// @p wasAsked says whether to report also that there is no update, or that it is unknown.
    void check(bool wasAsked)
    {
        if (m_updater->isBusy()) {
            return;
        }
        m_wasAsked = wasAsked;
        if (wasAsked) {
            say(Information, i18n("Looking for updates…"));
        }
        m_updater->check();
    }

private:
    static QString appName()
    {
        return QGuiApplication::applicationDisplayName();
    }

    static QString currentVersion()
    {
        return QCoreApplication::applicationVersion();
    }

    void say(MessageType type, const QString &text)
    {
        qDeleteAll(m_buttons);
        m_buttons.clear();
        setMessageType(type);
        setText(text);
        show();
    }

    template<typename Run>
    void addButton(const QString &name, const QString &text, const QString &icon, Run run)
    {
        auto *action = new QAction(QIcon::fromTheme(icon), text, this);
        action->setObjectName(name);
        connect(action, &QAction::triggered, this, run);
        addAction(action);
        m_buttons << action;
    }

    void addPageButton()
    {
        addButton(QStringLiteral("releasePageButton"), i18nc("@action:button", "Open Release Page"), QStringLiteral("internet-web-browser"), [this] {
            QDesktopServices::openUrl(m_release.page);
        });
    }

    void offer(const Release &release)
    {
        m_release = release;
        say(Information, i18n("%1 %2 is available. You have %3.", appName(), release.version.toString(), currentVersion()));
        if (!release.file.isEmpty()) {
            addButton(QStringLiteral("updateButton"), i18nc("@action:button", "Update Now"), QStringLiteral("system-software-update"), [this] {
                say(Information, i18n("Downloading %1 %2…", appName(), m_release.version.toString()));
                m_updater->install(m_release);
            });
        }
        addPageButton();
    }

    MainWindow *m_window;
    Updater *m_updater;
    /// Found at the start, because the update replaces the file.
    QString m_program;
    Release m_release;
    QList<QAction *> m_buttons;
    bool m_wasAsked = false;
};

void showAbout(MainWindow *window)
{
    auto *dialog = new KAboutApplicationDialog(KAboutData::applicationData(), window);
    dialog->setObjectName(QStringLiteral("aboutDialog"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->open();
}
}

void addHelp(MainWindow *window)
{
    auto *notice = new UpdateNotice(window);
    window->addNotice(notice);
    window->commands()->add({
        .id = QStringLiteral("help.checkForUpdates"),
        .text = i18nc("@action", "Check for &Updates"),
        .icon = QStringLiteral("system-software-update"),
        .menu = MenuId::Help,
        .section = 0,
        .run = [notice] { notice->check(true); },
        .isAvailable = {},
    });
    QAction *automatic = window->commands()->add({
        .id = QStringLiteral("help.checkAutomatically"),
        .text = i18nc("@action", "Check for Updates &Daily"),
        .icon = {},
        .menu = MenuId::Help,
        .section = 0,
        .run = [] { Updater::setAutomatic(!Updater::isAutomatic()); },
        .isAvailable = {},
    });
    automatic->setCheckable(true);
    automatic->setChecked(Updater::isAutomatic());
    window->commands()->add({
        .id = QStringLiteral("help.about"),
        .text = i18nc("@action", "&About %1", QGuiApplication::applicationDisplayName()),
        .icon = QStringLiteral("help-about"),
        .menu = MenuId::Help,
        .section = 10,
        .run = [window] { showAbout(window); },
        .isAvailable = {},
    });

    // Not at once, so that it doesn't slow the start. Later checks are for a window that stays open for days.
    const auto checkIfDue = [notice] {
        if (Updater::isDue()) {
            notice->check(false);
        }
    };
    QTimer::singleShot(2s, notice, checkIfDue);
    auto *timer = new QTimer(notice);
    QObject::connect(timer, &QTimer::timeout, notice, checkIfDue);
    timer->start(1h);
}
