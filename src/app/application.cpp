#include "app/application.h"

#include "app/appinfo.h"
#include "app/recentrepositories.h"
#include "windows/mainwindow.h"

#include <KAboutData>
#include <KLocalizedString>

#include <QCommandLineParser>

void setUpApplication()
{
    KLocalizedString::setApplicationDomain(AppInfo::name);
    KAboutData about(QString::fromLatin1(AppInfo::name), QString::fromLatin1(AppInfo::displayName), QString::fromLatin1(AppInfo::version));
    about.setShortDescription(i18n("Browse and manage Git repositories"));
    KAboutData::setApplicationData(about);
}

std::unique_ptr<MainWindow> launchMainWindow(const QStringList &arguments)
{
    QCommandLineParser parser;
    parser.addPositionalArgument(QStringLiteral("path"), i18n("Repository to open, or any folder inside it."), QStringLiteral("[path]"));
    KAboutData::applicationData().setupCommandLine(&parser);
    parser.process(arguments);

    auto window = std::make_unique<MainWindow>();
    window->show();
    if (const QStringList paths = parser.positionalArguments(); !paths.isEmpty()) {
        window->openRepository(paths.first());
    } else if (const QString last = RecentRepositories::lastOpen(); !last.isEmpty()) {
        window->openRecentRepository(last);
    }
    return window;
}
