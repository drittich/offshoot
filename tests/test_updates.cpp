#include "app/appinfo.h"
#include "app/application.h"
#include "app/updater.h"
#include "harness/appdriver.h"
#include "harness/environment.h"
#include "harness/fixtures.h"
#include "windows/mainwindow.h"

#include <KMessageWidget>

#include <QAction>
#include <QApplication>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QProcess>
#include <QTcpServer>
#include <QTcpSocket>

using namespace Qt::StringLiterals;

namespace
{
/// Answers as GitHub does, from this computer.
class Server : public QTcpServer
{
public:
    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                const QByteArray path = socket->readAll().split(' ').value(1);
                requests << path;
                const bool isKnown = answers.contains(path);
                const QByteArray body = answers.value(path);
                socket->write((isKnown ? "HTTP/1.1 200 OK" : "HTTP/1.1 404 Not Found") + QByteArray("\r\nConnection: close\r\nContent-Length: ")
                              + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
        Updater::setServer(QUrl(address(u""_s)));
    }

    QString address(const QString &path) const
    {
        return u"http://127.0.0.1:%1%2"_s.arg(serverPort()).arg(path);
    }

    void publish(const QString &tag, const QByteArray &file, const QByteArray &checksumOf)
    {
        const QString digest = u"sha256:"_s + QString::fromLatin1(QCryptographicHash::hash(checksumOf, QCryptographicHash::Sha256).toHex());
        const auto asset = [&](const QString &name) {
            return QJsonObject{{u"name"_s, name}, {u"digest"_s, digest}, {u"browser_download_url"_s, address(u"/files/"_s + name)}};
        };
        const QJsonObject release{
            {u"tag_name"_s, tag},
            {u"html_url"_s, address(u"/page"_s)},
            {u"assets"_s, QJsonArray{asset(u"offshoot-9.0-1.other.rpm"_s), asset(u"offshoot-9.0-1.test.rpm"_s)}},
        };
        answers[latest()] = QJsonDocument(release).toJson();
        answers["/files/offshoot-9.0-1.test.rpm"] = file;
    }

    static QByteArray latest()
    {
        return QByteArray("/repos/") + AppInfo::repository + "/releases/latest";
    }

    QHash<QByteArray, QByteArray> answers;
    QByteArrayList requests;
};

/// Stand-ins for pkexec and dnf, so that nothing real is ever installed.
class Installer
{
public:
    explicit Installer(const QByteArray &script)
        : m_directory(newTemporaryDirectory())
        , m_path(qgetenv("PATH"))
    {
        write(u"pkexec"_s, "for f in \"$@\"; do echo \"$f\"; done > '" + QFile::encodeName(note()) + "'\n" + script);
        write(u"dnf"_s, "exit 99\n");
        qputenv("PATH", QByteArray(QFile::encodeName(m_directory) + ':' + m_path));
    }
    ~Installer()
    {
        qputenv("PATH", m_path);
    }
    Q_DISABLE_COPY_MOVE(Installer)

    QStringList arguments() const
    {
        QFile file(note());
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts) : QStringList();
    }

private:
    QString note() const
    {
        return m_directory + u"/note"_s;
    }
    void write(const QString &name, const QByteArray &script) const
    {
        QFile file(m_directory + u'/' + name);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("#!/bin/sh\n" + script);
        file.close();
        QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

    QString m_directory;
    QByteArray m_path;
};

QString notice(const AppDriver &app)
{
    const auto *widget = app.find<KMessageWidget>(u"updateNotice"_s);
    return widget ? widget->text() : QString();
}

QAction *button(const AppDriver &app, const QString &name)
{
    const auto *widget = app.find<KMessageWidget>(u"updateNotice"_s);
    return widget ? widget->findChild<QAction *>(name) : nullptr;
}

void askForUpdates(const AppDriver &app)
{
    app.menuItem(u"Help"_s, u"Check for Updates"_s)->trigger();
}
}

class TestUpdates : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        Updater::setPackage(u"1.test.rpm"_s);
    }
    void cleanup()
    {
        Updater::setServer({});
    }

    void showsVersion()
    {
        const AppDriver app;
        app.menuItem(u"Help"_s, u"About Offshoot"_s)->trigger();
        const auto *dialog = app.find<QDialog>(u"aboutDialog"_s);
        QVERIFY(dialog);
        QStringList texts;
        const QList<QLabel *> labels = dialog->findChildren<QLabel *>();
        for (const QLabel *label : labels) {
            texts << label->text();
        }
        QVERIFY2(texts.join(u'\n').contains(QLatin1String(AppInfo::version)), qPrintable(texts.join(u'\n')));
    }

    void endsAfterCommandLineOption_data()
    {
        QTest::addColumn<QString>("option");
        QTest::addColumn<QByteArray>("output");
        QTest::newRow("version") << u"--version"_s << QByteArray(AppInfo::version);
        QTest::newRow("license") << u"--license"_s << QByteArray("MIT");
    }
    void endsAfterCommandLineOption()
    {
        QFETCH(const QString, option);
        QFETCH(const QByteArray, output);
        QProcess process;
        process.start(QCoreApplication::applicationDirPath() + u'/' + QLatin1String(AppInfo::name), {option});
        QVERIFY(process.waitForFinished(10000));
        QCOMPARE(process.exitCode(), 0);
        const QByteArray printed = process.readAllStandardOutput();
        QVERIFY2(printed.contains(output), printed.constData());
    }

    void installsUpdate()
    {
        Server server;
        server.publish(u"v9.0"_s, "package", "package");
        const Installer installer("cat \"$4\" | grep -q '^package$'\n");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY2(notice(app).contains(u"9.0 is available"_s), qPrintable(notice(app)));
        QVERIFY(installer.arguments().isEmpty());
        button(app, u"updateButton"_s)->trigger();
        QTRY_VERIFY2(notice(app).contains(u"9.0 is installed"_s), qPrintable(notice(app)));
        QCOMPARE(installer.arguments().first(3), QStringList({u"dnf"_s, u"install"_s, u"--assumeyes"_s}));
        QVERIFY(installer.arguments().value(3).endsWith(u"/offshoot-9.0-1.test.rpm"_s));
        QVERIFY(button(app, u"restartButton"_s));
    }

    void refusesDamagedFile()
    {
        Server server;
        server.publish(u"v9.0"_s, "something else", "package");
        const Installer installer("exit 0\n");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY(button(app, u"updateButton"_s));
        button(app, u"updateButton"_s)->trigger();
        QTRY_VERIFY2(notice(app).contains(u"checksum"_s), qPrintable(notice(app)));
        QVERIFY(installer.arguments().isEmpty());
    }

    void offersAgainWithoutPassword()
    {
        Server server;
        server.publish(u"v9.0"_s, "package", "package");
        const Installer installer("exit 126\n");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY(button(app, u"updateButton"_s));
        button(app, u"updateButton"_s)->trigger();
        QTRY_VERIFY(!installer.arguments().isEmpty());
        QTRY_VERIFY2(notice(app).contains(u"9.0 is available"_s), qPrintable(notice(app)));
        QVERIFY(button(app, u"updateButton"_s));
    }

    void showsWhyInstallingFailed()
    {
        Server server;
        server.publish(u"v9.0"_s, "package", "package");
        const Installer installer("echo 'nothing provides libthing' >&2; exit 1\n");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY(button(app, u"updateButton"_s));
        button(app, u"updateButton"_s)->trigger();
        QTRY_VERIFY2(notice(app).contains(u"nothing provides libthing"_s), qPrintable(notice(app)));
        QVERIFY(button(app, u"releasePageButton"_s));
    }

    void offersOnlyThePageWithoutMatchingPackage()
    {
        Updater::setPackage(u"unknown.deb"_s);
        Server server;
        server.publish(u"v9.0"_s, "package", "package");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY(button(app, u"releasePageButton"_s));
        QVERIFY(!button(app, u"updateButton"_s));
    }

    void saysWhenThereIsNoUpdate()
    {
        Server server;
        server.publish(u"v"_s + QLatin1String(AppInfo::version), "package", "package");
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY2(notice(app).contains(u"is the latest version"_s), qPrintable(notice(app)));
    }

    void saysWhenThereIsNoRelease()
    {
        const Server server;
        const AppDriver app;
        askForUpdates(app);
        QTRY_VERIFY2(notice(app).contains(u"No release has been published"_s), qPrintable(notice(app)));
    }

    void checksOnceADay()
    {
        Server server;
        server.publish(u"v9.0"_s, "package", "package");
        {
            const AppDriver app;
            QTRY_VERIFY2(notice(app).contains(u"9.0 is available"_s), qPrintable(notice(app)));
        }
        QCOMPARE(server.requests, QByteArrayList({Server::latest()}));
        QVERIFY(!Updater::isDue());
    }

    void canBeSwitchedOff()
    {
        const Server server;
        const AppDriver app;
        QAction *automatic = app.menuItem(u"Help"_s, u"Check for Updates Daily"_s);
        QVERIFY(automatic->isChecked());
        QVERIFY(Updater::isDue());
        automatic->trigger();
        QVERIFY(!automatic->isChecked());
        QVERIFY(!Updater::isDue());
    }
};

APP_TEST_MAIN(TestUpdates)

#include "test_updates.moc"
