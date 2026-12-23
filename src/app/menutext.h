#pragma once

#include <QString>

/// The text for an action or button that shows a name as it is. They would otherwise take "&" for an accelerator.
inline QString menuText(QString name)
{
    return name.replace(QLatin1Char('&'), QLatin1String("&&"));
}
