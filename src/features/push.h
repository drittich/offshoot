#pragma once

struct Ref;
class MainWindow;

/// What the user has just done in the same step as a push. Messages then make clear that it is kept whatever happens to the push.
enum class BeforePush {
    Nothing,
    Committed,
    Amended,
};

/// Pushes the current branch to its upstream without asking. If that isn't possible or might not be what the user means, opens
/// the push dialog, which explains why.
void quickPush(MainWindow *window, BeforePush before = BeforePush::Nothing);

/// Whether a remote branch can be deleted on its remote, which must be configured.
bool canDeleteRemoteBranch(const MainWindow *window, const Ref &branch);
/// Deletes a branch on its remote. Asks first.
void deleteRemoteBranch(MainWindow *window, const Ref &branch);
