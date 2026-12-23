#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

class MainWindow;

/// Like Confirmation in windows/actiondialogs.h, for a question about things of several kinds, or about so many that all of them
/// have to be shown.
struct ListConfirmation {
    struct Items {
        /// The list's object name.
        QString name;
        /// Says what the items are and what happens to them.
        QString heading;
        QStringList items;
    };

    QString title;
    /// The question, naming what is affected.
    QString question;
    /// What exactly will happen, apart from the lists.
    QString consequences;
    /// Those without items aren't shown.
    QList<Items> lists;
    /// The button that goes ahead, and its Freedesktop icon name.
    QString button;
    QString icon;
};

/// Asks, with Cancel as the default, and calls @p confirmed only if the user agrees.
void confirmLists(MainWindow *window, const ListConfirmation &confirmation, const std::function<void()> &confirmed);
