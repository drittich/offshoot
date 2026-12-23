#include "git/credentials.h"

#include <QRegularExpression>

namespace
{
/// "scheme://user" and ":password@". A password that should have been escaped may contain any character
/// but a space, so this goes up to the last @. Digits and a slash after the colon are a port instead.
const QRegularExpression &passwordPattern()
{
    static const QRegularExpression pattern(QStringLiteral("([a-z][a-z0-9+.-]*://[^\\s/:@]*):(?!\\d+/)\\S*@"), QRegularExpression::CaseInsensitiveOption);
    return pattern;
}
}

QString withoutCredentials(const QString &text)
{
    static const QRegularExpression httpUser(QStringLiteral("(https?://)[^\\s/?#]*@"), QRegularExpression::CaseInsensitiveOption);
    // ssh repeats the address it was given as "user:password@host".
    static const QRegularExpression noScheme(QStringLiteral("([^\\s/:@'\"]+):[^\\s/:@]+@(?=[^\\s{])"));
    QString result = text;
    result.replace(passwordPattern(), QStringLiteral("\\1:***@"));
    result.replace(noScheme, QStringLiteral("\\1:***@"));
    result.replace(httpUser, QStringLiteral("\\1***@"));
    return result;
}

QString withoutPassword(const QString &address)
{
    QString result = address;
    return result.replace(passwordPattern(), QStringLiteral("\\1@"));
}
