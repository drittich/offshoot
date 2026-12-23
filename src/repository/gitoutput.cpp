#include "repository/gitoutput.h"

QList<QByteArray> splitItems(const QByteArray &output)
{
    QList<QByteArray> items = output.split('\0');
    items.removeAll({});
    return items;
}

QByteArray withoutFinalNewline(QByteArray output)
{
    if (output.endsWith('\n')) {
        output.chop(1);
    }
    return output;
}
