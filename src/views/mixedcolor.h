#pragma once

#include <QColor>

/// A colour between two others. An @p amount of 0 gives @p base, and 1 gives @p color.
inline QColor mixedColor(const QColor &base, const QColor &color, float amount)
{
    return QColor::fromRgbF(base.redF() + (color.redF() - base.redF()) * amount,
                            base.greenF() + (color.greenF() - base.greenF()) * amount,
                            base.blueF() + (color.blueF() - base.blueF()) * amount);
}
