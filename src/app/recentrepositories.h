#pragma once

#include <QString>
#include <QStringList>

/// The repositories opened before, kept in the application's configuration. Paths are repository roots.
namespace RecentRepositories
{
/// Most recent first, without duplicates.
QStringList list();

/// Records that a repository was opened: it moves to the front of the list and is the last one open.
void add(const QString &root);

/// Forgets a repository, and doesn't reopen it at startup.
void remove(const QString &root);

/// The repository to reopen at startup, or empty if it was closed.
QString lastOpen();
/// Records that the open repository was closed, so nothing is reopened at startup.
void clearLastOpen();
}
