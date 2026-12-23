#include "harness/environment.h"

#include "app/appinfo.h"
#include "app/settingssync.h"
#include "app/updater.h"

#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

namespace
{
std::unique_ptr<QTemporaryDir> sandbox;
int directoryCount = 0;
}

TestEnvironment::TestEnvironment()
{
    Updater::setServer({}); // Tests must not use the network.
    sandbox = std::make_unique<QTemporaryDir>();
    if (!sandbox->isValid()) {
        qFatal("Could not create a temporary directory: %s", qPrintable(sandbox->errorString()));
    }

    const QStringList inherited = QProcessEnvironment::systemEnvironment().keys();
    for (const QString &name : inherited) {
        for (const char *prefix : {"GIT_", "SSH_", "XDG_", "LC_", "KDE_", "QT_", "DISPLAY", "WAYLAND_", "LANGUAGE"}) {
            // Library search paths must survive for runs against an unpacked Qt or KF.
            if (name.startsWith(QLatin1String(prefix)) && name != QLatin1String("QT_PLUGIN_PATH") && name != QLatin1String("XDG_DATA_DIRS")) {
                qunsetenv(name.toLocal8Bit().constData());
            }
        }
    }

    const QDir root(QDir(sandbox->path()).canonicalPath());
    const auto setDirectory = [&root](const char *variable, const QString &name) {
        root.mkpath(name);
        qputenv(variable, QFile::encodeName(root.filePath(name)));
    };
    setDirectory("HOME", QStringLiteral("home"));
    setDirectory("XDG_CONFIG_HOME", QStringLiteral("home/.config"));
    setDirectory("XDG_CACHE_HOME", QStringLiteral("home/.cache"));
    setDirectory("XDG_DATA_HOME", QStringLiteral("home/.local/share"));
    setDirectory("XDG_STATE_HOME", QStringLiteral("home/.local/state"));
    setDirectory("XDG_RUNTIME_DIR", QStringLiteral("runtime"));
    QFile::setPermissions(root.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    qputenv("DBUS_SESSION_BUS_ADDRESS", "disabled:");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("LANG", "C.UTF-8");
    qputenv("TZ", "UTC");

    // A test that expects a password prompt sets its own.
    qputenv("SSH_ASKPASS", "/bin/false");

    qputenv("GIT_CONFIG_NOSYSTEM", "1");
    // Git must not find a repository around the temporary directory.
    qputenv("GIT_CEILING_DIRECTORIES", QFile::encodeName(root.path()));
    QFile config(root.filePath(QStringLiteral("home/.gitconfig")));
    if (!config.open(QIODevice::WriteOnly)) {
        qFatal("Could not write the test Git configuration");
    }
    config.write(
        "[user]\n"
        "\tname = Test User\n"
        "\temail = test@example.com\n"
        "[init]\n"
        "\tdefaultBranch = main\n"
        "[commit]\n"
        "\tgpgSign = false\n"
        "[tag]\n"
        "\tgpgSign = false\n");
}

TestEnvironment::~TestEnvironment()
{
    sandbox.reset();
}

void prepareSettings()
{
    static QByteArray previousTest;
    const QByteArray test = QByteArray(QTest::currentTestFunction()) + ':' + QTest::currentDataTag();
    const KSharedConfig::Ptr config = KSharedConfig::openConfig();
    syncSettings(*config);
    if (test != previousTest) {
        previousTest = test;
        for (const char *variable : {"XDG_CONFIG_HOME", "XDG_STATE_HOME"}) {
            QDir directory(qEnvironmentVariable(variable));
            const QStringList files = directory.entryList({QLatin1String(AppInfo::name) + QLatin1Char('*')}, QDir::Files);
            for (const QString &file : files) {
                directory.remove(file);
            }
        }
    }
    config->reparseConfiguration();
}

QString newTemporaryDirectory()
{
    const QString path = QDir(sandbox->path()).canonicalPath() + QStringLiteral("/%1").arg(++directoryCount);
    QDir().mkpath(path);
    return path;
}

bool isInThisPart(int row)
{
    const QByteArray setting = qgetenv("TEST_PART"); // "2/6" is the second of six.
    if (setting.isEmpty()) {
        return true;
    }
    const QList<QByteArray> numbers = setting.split('/');
    const int part = numbers.value(0).toInt();
    const int count = numbers.value(1).toInt();
    if (part < 1 || part > count) {
        qFatal("TEST_PART is \"%s\", which isn't a part such as \"2/6\"", setting.constData());
    }
    return row % count == part - 1;
}
