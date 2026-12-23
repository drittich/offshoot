#pragma once

#include "repository/checkout.h"

class MainWindow;

/**
 * Checks something out. First it asks about anything the user should decide: commits that no branch or tag
 * has, and whether to keep, stash or discard uncommitted changes. Creating a branch at HEAD changes no files,
 * so that doesn't ask.
 *
 * @p name is what the user calls the target, and @p failure what to say if it fails.
 */
void checkOut(MainWindow *window, const CheckoutTarget &target, const QString &name, const QString &failure);
