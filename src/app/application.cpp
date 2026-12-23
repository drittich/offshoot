#include "app/application.h"

#include "app/appinfo.h"
#include "app/recentrepositories.h"
#include "windows/mainwindow.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>

void setUpApplication()
{
    KLocalizedString::setApplicationDomain(AppInfo::name);
    KAboutData about(QString::fromLatin1(AppInfo::name), QString::fromLatin1(AppInfo::displayName), QString::fromLatin1(AppInfo::version));
    about.setShortDescription(i18n("Browse and manage Git repositories"));
    about.setLicense(KAboutLicense::MIT);
    // Lets the desktop match windows to the launcher entry, and so find their icon.
    about.setDesktopFileName(QString::fromLatin1(AppInfo::id));
    KAboutData::setApplicationData(about);
    // Other desktops' themes lack many of the icons.
    QIcon::setFallbackThemeName(QStringLiteral("breeze"));
    QApplication::setWindowIcon(QIcon::fromTheme(QString::fromLatin1(AppInfo::id)));
}

MainWindow *launchMainWindow(const QStringList &arguments)
{
    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("path"), i18n("Repository to open, or any folder inside it."), QStringLiteral("[path]"));
    KAboutData::applicationData().setupCommandLine(&parser);
    parser.process(arguments);
    KAboutData::applicationData().processCommandLine(&parser); // Options such as --license, which end the app.

    auto *window = new MainWindow;
    window->show();
    if (const QStringList paths = parser.positionalArguments(); !paths.isEmpty()) {
        window->openRepository(paths.first());
    } else if (const QString last = RecentRepositories::lastOpen(); !last.isEmpty()) {
        window->openRecentRepository(last);
    }
    return window;
}
