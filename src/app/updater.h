#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVersionNumber>

class QNetworkAccessManager;
class QNetworkReply;

/// A published version.
struct Release {
    QVersionNumber version;
    /// Describes it, with all its files.
    QUrl page;
    /// The package for this computer. Empty if there is none, or it can't be installed from here.
    QUrl file;
    QString fileName;
    QByteArray sha256;
};

/**
 * Finds newer releases on GitHub and installs them with the system's package manager.
 *
 * It does one thing at a time. The request to GitHub contains nothing about the user or their repositories.
 */
class Updater : public QObject
{
    Q_OBJECT

public:
    explicit Updater(QObject *parent = nullptr);

    /// Asks for the latest release. Ends with available(), upToDate() or checkFailed().
    void check();
    /// Downloads a release that has a file, checks it and installs it. Ends with installed(), cancelled() or installFailed().
    /// Once the package manager runs, it finishes even if this object is deleted, and the application stays until then.
    void install(const Release &release);
    bool isBusy() const;

    /// Whether to look for updates without being asked. The setting is remembered.
    static bool isAutomatic();
    static void setAutomatic(bool automatic);
    /// Whether to look for one now without being asked: at most once a day, and only from a package.
    static bool isDue();

    /// For tests: where to ask instead of GitHub, and nowhere if @p server is empty.
    static void setServer(const QUrl &server);
    /// For tests: the end of the package's file name.
    static void setPackage(const QString &package);

Q_SIGNALS:
    void available(const Release &release);
    void upToDate();
    void checkFailed(const QString &reason);
    void downloading(int percent);
    void installing();
    void installed();
    /// The user didn't give the password.
    void cancelled();
    void installFailed(const QString &reason);

private:
    QNetworkReply *get(const QUrl &url);
    void readRelease(QNetworkReply *reply);
    void installFile(const QString &path);

    QNetworkAccessManager *m_network;
    QPointer<QNetworkReply> m_reply;
    bool m_isInstalling = false;
};
