#include "app/updater.h"

#include "app/appinfo.h"
#include "app/settingssync.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QEventLoopLocker>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <chrono>
#include <memory>

using namespace std::chrono_literals;

namespace
{
constexpr char automaticKey[] = "CheckAutomatically";
constexpr char lastCheckKey[] = "LastCheck";

QUrl server(QStringLiteral("https://api.github.com"));
QString package = QString::fromLatin1(AppInfo::package);

KConfigGroup settings()
{
    const KSharedConfig::Ptr config = KSharedConfig::openConfig();
    config->reparseConfiguration();
    return config->group(QStringLiteral("Updates"));
}

/// The command that installs a package file, without the file. Empty if this system has none for it.
QStringList installCommand()
{
    const auto has = [](const char *program) {
        return !QStandardPaths::findExecutable(QString::fromLatin1(program)).isEmpty();
    };
    if (!has("pkexec")) {
        return {};
    }
    if (package.endsWith(QLatin1String(".rpm"))) {
        if (has("dnf")) {
            return {QStringLiteral("dnf"), QStringLiteral("install"), QStringLiteral("--assumeyes")};
        }
        if (has("zypper")) {
            return {QStringLiteral("zypper"), QStringLiteral("--non-interactive"), QStringLiteral("install"), QStringLiteral("--allow-unsigned-rpm")};
        }
    } else if (package.endsWith(QLatin1String(".deb")) && has("apt-get")) {
        return {QStringLiteral("apt-get"), QStringLiteral("install"), QStringLiteral("--assume-yes")};
    } else if (package.endsWith(QLatin1String(".pkg.tar.zst")) && has("pacman")) {
        return {QStringLiteral("pacman"), QStringLiteral("--upgrade"), QStringLiteral("--noconfirm")};
    }
    return {};
}

/// Only GitHub over an encrypted connection, except in tests.
bool isTrusted(const QUrl &url)
{
    return url.scheme() == QLatin1String("https") || url.host() == server.host();
}

/// The end of what a program wrote, which says why it failed.
QString lastLines(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    constexpr qsizetype maximumLines = 6;
    const QStringList lines = QString::fromLocal8Bit(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return lines.mid(qMax(0, lines.size() - maximumLines)).join(QLatin1Char('\n'));
}
}

Updater::Updater(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
    m_network->setTransferTimeout(30s); // Without any data.
}

bool Updater::isBusy() const
{
    return m_reply || m_isInstalling;
}

bool Updater::isAutomatic()
{
    return settings().readEntry(automaticKey, true);
}

void Updater::setAutomatic(bool automatic)
{
    KConfigGroup group = settings();
    group.writeEntry(automaticKey, automatic);
    syncSettings(group);
}

bool Updater::isDue()
{
    const QDateTime last = settings().readEntry(lastCheckKey, QDateTime());
    const QDateTime now = QDateTime::currentDateTime();
    // A time in the future is from a clock that was wrong.
    const bool isRecent = last.isValid() && last <= now && last.addDays(1) > now;
    return !server.isEmpty() && !package.isEmpty() && isAutomatic() && !isRecent;
}

void Updater::setServer(const QUrl &url)
{
    server = url;
}

void Updater::setPackage(const QString &name)
{
    package = name;
}

QNetworkReply *Updater::get(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("%1/%2").arg(QLatin1String(AppInfo::displayName), QLatin1String(AppInfo::version)));
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::finished, m_reply, &QObject::deleteLater);
    return m_reply;
}

void Updater::check()
{
    if (isBusy()) {
        return;
    }
    if (server.isEmpty()) {
        Q_EMIT checkFailed(i18n("There is nowhere to look for updates."));
        return;
    }
    KConfigGroup group = settings();
    group.writeEntry(lastCheckKey, QDateTime::currentDateTime());
    syncSettings(group);

    QUrl url = server;
    url.setPath(QStringLiteral("/repos/%1/releases/latest").arg(QLatin1String(AppInfo::repository)));
    QNetworkReply *reply = get(url);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_reply.clear();
        readRelease(reply);
    });
}

void Updater::readRelease(QNetworkReply *reply)
{
    if (reply->error() == QNetworkReply::ContentNotFoundError) {
        Q_EMIT checkFailed(i18n("No release has been published."));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        Q_EMIT checkFailed(reply->errorString());
        return;
    }
    const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
    QString tag = json[QLatin1String("tag_name")].toString();
    if (tag.startsWith(QLatin1Char('v'))) {
        tag.remove(0, 1);
    }
    Release release{.version = QVersionNumber::fromString(tag), .page = QUrl(json[QLatin1String("html_url")].toString()), .file = {}, .fileName = {}, .sha256 = {}};
    if (release.version.isNull() || !isTrusted(release.page)) {
        Q_EMIT checkFailed(i18n("The answer from GitHub could not be read."));
        return;
    }
    if (release.version <= QVersionNumber::fromString(QLatin1String(AppInfo::version))) {
        Q_EMIT upToDate();
        return;
    }
    const QJsonArray files = json[QLatin1String("assets")].toArray();
    for (const QJsonValue &file : files) {
        const QString name = file[QLatin1String("name")].toString();
        const QString digest = file[QLatin1String("digest")].toString();
        const QUrl url(file[QLatin1String("browser_download_url")].toString());
        const QString algorithm = QStringLiteral("sha256:");
        // Without a checksum, the page is all that can be offered.
        if (!package.isEmpty() && name.endsWith(package) && !name.contains(QLatin1Char('/')) && digest.startsWith(algorithm) && isTrusted(url)
            && !installCommand().isEmpty()) {
            release.file = url;
            release.fileName = name;
            release.sha256 = QByteArray::fromHex(digest.sliced(algorithm.size()).toLatin1());
            break;
        }
    }
    Q_EMIT available(release);
}

void Updater::install(const Release &release)
{
    if (isBusy() || release.file.isEmpty()) {
        return;
    }
    QNetworkReply *reply = get(release.file);
    connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (total > 0) {
            Q_EMIT downloading(int(received * 100 / total));
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, release] {
        m_reply.clear();
        if (reply->error() != QNetworkReply::NoError) {
            Q_EMIT installFailed(reply->errorString());
            return;
        }
        const QByteArray contents = reply->readAll();
        if (QCryptographicHash::hash(contents, QCryptographicHash::Sha256) != release.sha256) {
            Q_EMIT installFailed(i18n("The downloaded file is damaged: its checksum is wrong. Nothing was installed."));
            return;
        }
        QDir directory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/update"));
        directory.removeRecursively(); // An earlier update.
        directory.mkpath(QStringLiteral("."));
        QSaveFile file(directory.filePath(release.fileName));
        if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
            Q_EMIT installFailed(i18n("%1 could not be written: %2", file.fileName(), file.errorString()));
            return;
        }
        installFile(file.fileName());
    });
}

void Updater::installFile(const QString &path)
{
    m_isInstalling = true;
    Q_EMIT installing();

    // Stopping a package manager halfway could damage the system. So this doesn't belong to the updater, keeps the
    // application from quitting, and writes to a file rather than to a pipe that could break.
    auto *process = new QProcess;
    const auto running = std::make_shared<QEventLoopLocker>();
    const QString output = path + QStringLiteral(".log");
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setStandardOutputFile(output);
    process->setStandardInputFile(QProcess::nullDevice());
    const auto finish = [this, updater = QPointer(this), process, running, output](bool succeeded, bool wasCancelled) {
        process->deleteLater();
        if (!updater) {
            return;
        }
        m_isInstalling = false;
        if (succeeded) {
            Q_EMIT installed();
        } else if (wasCancelled) {
            Q_EMIT cancelled();
        } else {
            Q_EMIT installFailed(lastLines(output));
        }
    };
    connect(process, &QProcess::finished, process, [finish](int exitCode, QProcess::ExitStatus status) {
        constexpr int dismissed = 126; // From pkexec.
        finish(status == QProcess::NormalExit && exitCode == 0, exitCode == dismissed);
    });
    connect(process, &QProcess::errorOccurred, process, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finish(false, false);
        }
    });
    process->start(QStringLiteral("pkexec"), installCommand() << path);
}
