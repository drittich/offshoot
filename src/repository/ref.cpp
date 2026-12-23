#include "repository/ref.h"

QByteArray shortRefName(const QByteArray &fullName)
{
    for (const QByteArrayView prefix : {"refs/heads/", "refs/remotes/", "refs/tags/"}) {
        if (fullName.startsWith(prefix)) {
            return fullName.sliced(prefix.size());
        }
    }
    return fullName;
}
