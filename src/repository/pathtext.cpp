#include "repository/pathtext.h"

#include <QStringDecoder>

namespace
{
/// The length of the UTF-8 sequence that a byte starts, if it starts one.
qsizetype sequenceLength(uchar lead)
{
    return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}
}

QString pathText(const QByteArray &path)
{
    QString text;
    for (qsizetype i = 0; i < path.size();) {
        QStringDecoder decoder(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless | QStringDecoder::Flag::ConvertInitialBom);
        const QByteArray sequence = path.mid(i, sequenceLength(uchar(path[i])));
        const QString character = decoder.decode(sequence);
        if (path[i] == '\n') {
            text += QLatin1String("\\n");
        } else if (path[i] == '\t') {
            text += QLatin1String("\\t");
        } else if (decoder.hasError() || character.isEmpty() || !(character.size() > 1 || character.front().isPrint())) {
            for (const char byte : sequence.first(decoder.hasError() ? 1 : sequence.size())) {
                text += QStringLiteral("\\x%1").arg(uint(uchar(byte)), 2, 16, QLatin1Char('0'));
            }
            i += decoder.hasError() ? 1 : sequence.size();
            continue;
        } else {
            text += character;
        }
        i += sequence.size();
    }
    return text;
}
