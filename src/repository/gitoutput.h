#pragma once

#include <QByteArray>
#include <QList>

/// Splits output in which a NUL ends each path or other item.
QList<QByteArray> splitItems(const QByteArray &output);

QByteArray withoutFinalNewline(QByteArray output);
