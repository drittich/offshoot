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
    // Lets the desktop match windows to the launcher entry, and so find their icon.
    about.setDesktopFileName(QString::fromLatin1(AppInfo::id));
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(QIcon::fromTheme(QString::fromLatin1(AppInfo::id)));
}

std::unique_ptr<MainWindow> launchMainWindow(const QStringList &arguments)
{
    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("path"), i18n("Repository to open, or any folder inside it."), QStringLiteral("[path]"));
    KAboutData::applicationData().setupCommandLine(&parser);
    parser.process(arguments);

    auto window = std::make_unique<MainWindow>();
    // KMainWindow deletes itself when closed, but here the caller owns it.
    window->setAttribute(Qt::WA_DeleteOnClose, false);
    window->show();
    if (const QStringList paths = parser.positionalArguments(); !paths.isEmpty()) {
        window->openRepository(paths.first());
    } else if (const QString last = RecentRepositories::lastOpen(); !last.isEmpty()) {
        window->openRecentRepository(last);
    }
    return window;
}
