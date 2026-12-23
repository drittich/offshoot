#pragma once

class MainWindow;
class QString;

/// Pulls a remote's branch into the current branch, merging or rebasing as Git is configured. If that isn't possible, opens the pull
/// dialog, which explains why.
void pullBranch(MainWindow *window, const QString &remote, const QString &branch);
