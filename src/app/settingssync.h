#pragma once

#include <kconfig_version.h>

/// Writes changed settings to disk before continuing. @p settings is a KConfig or KConfigGroup.
template<typename T>
void syncSettings(T &settings)
{
#if KCONFIG_VERSION >= ((6 << 16) | (33 << 8))
    settings.syncNow();
#else
    settings.sync(); // It did the same before syncNow() existed.
#endif
}
