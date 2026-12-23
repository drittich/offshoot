#include "repository/refname.h"

#include <KLocalizedString>

namespace
{
/// The rules of "git check-ref-format --branch", which "git tag" follows as well.
QString formatProblem(const QString &name)
{
    if (name.isEmpty()) {
        return i18n("Enter a name.");
    }
    for (const QChar character : name) {
        if (character == QLatin1Char(' ')) {
            return i18n("The name can’t contain spaces.");
        }
        if (character < QLatin1Char(' ') || character == QChar(0x7f)) {
            return i18n("The name can’t contain control characters.");
        }
        if (QStringLiteral("~^:?*[\\").contains(character)) {
            return i18n("The name can’t contain “%1”.", character);
        }
    }
    for (const QString &sequence : {QStringLiteral(".."), QStringLiteral("@{")}) {
        if (name.contains(sequence)) {
            return i18n("The name can’t contain “%1”.", sequence);
        }
    }
    if (name == QLatin1String("@") || name == QLatin1String("HEAD")) {
        return i18n("Git reserves the name “%1”.", name);
    }
    if (name.startsWith(QLatin1Char('-'))) {
        return i18n("The name can’t start with “-”.");
    }
    if (name.endsWith(QLatin1Char('.'))) {
        return i18n("The name can’t end with a dot.");
    }
    const QStringList parts = name.split(QLatin1Char('/'));
    for (const QString &part : parts) {
        if (part.isEmpty()) {
            return i18n("The name can’t start or end with a slash, or contain two in a row.");
        }
        if (part.startsWith(QLatin1Char('.'))) {
            return i18n("No part of the name can start with a dot.");
        }
        if (part.endsWith(QLatin1String(".lock"))) {
            return i18n("No part of the name can end with “.lock”.");
        }
    }
    return {};
}
}

QString refNameProblem(Ref::Kind kind, const QString &name, const QList<Ref> &existing)
{
    if (const QString problem = formatProblem(name); !problem.isEmpty()) {
        return problem;
    }
    const bool isTag = kind == Ref::Kind::Tag;
    for (const Ref &ref : existing) {
        if (ref.kind != kind) {
            continue;
        }
        if (ref.name == name) {
            return isTag ? i18n("There is already a tag called “%1”.", name) : i18n("There is already a branch called “%1”.", name);
        }
        // Git stores names like paths, so a name can't be a file and a folder at once.
        if (name.startsWith(ref.name + QLatin1Char('/')) || ref.name.startsWith(name + QLatin1Char('/'))) {
            return isTag ? i18n("Git can’t have this tag as well as the existing tag “%1”.", ref.name)
                         : i18n("Git can’t have this branch as well as the existing branch “%1”.", ref.name);
        }
    }
    return {};
}
