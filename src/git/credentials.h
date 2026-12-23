#pragma once

#include <QString>

/**
 * Hides the credentials in any addresses in @p text, for showing it to people. Passwords become "***".
 * So does the user name in an http address, because it may be an access token.
 */
QString withoutCredentials(const QString &text);

/// Removes the password from one address, or returns it unchanged if there is none.
QString withoutPassword(const QString &address);
