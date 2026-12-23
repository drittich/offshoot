#pragma once

#include <QByteArray>
#include <QString>

/// A path as text on one line. Bytes that can't be shown, such as newlines or invalid UTF-8, are
/// written like \n and \xE9, so that different paths stay different. For display only.
QString pathText(const QByteArray &path);
