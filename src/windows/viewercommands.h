#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

class CommandRegistry;
class FileViewer;

/**
 * The keys and the context menu of a window's text and diff viewers.
 *
 * Every viewer needs to be added. The commands act on the one that has, or last had, the focus. Whether
 * syntax colours and changed words are shown is a preference, which all of them follow, in every window.
 */
class ViewerCommands : public QObject
{
    Q_OBJECT

public:
    explicit ViewerCommands(CommandRegistry *commands);
    ~ViewerCommands() override;

    void addViewer(FileViewer *viewer);

private:
    /// Shows every viewer of this window as the preferences now say.
    void followPreferences();
    void addCommands(FileViewer *viewer);
    void setCurrent(FileViewer *viewer);
    void updateToggles();
    void toggle(const char *setting);
    void applyPreferences(FileViewer *viewer) const;

    CommandRegistry *m_commands;
    QList<QPointer<FileViewer>> m_viewers;
    QPointer<FileViewer> m_current;
};
