#pragma once

#include "repository/merge.h"

#include <QByteArray>
#include <QDialog>
#include <QList>
#include <QString>

class QComboBox;
class QRadioButton;

/// Something that can be merged.
struct MergeSource {
    /// A ref's full name, or a commit's id.
    QByteArray revision;
    /// What the list shows.
    QString text;
    /// What to call it in messages.
    QString name;
};

/// Asks what to merge into the current branch, and how.
class MergeDialog : public QDialog
{
    Q_OBJECT

public:
    /// Suggests the first source if @p hasSuggestion. Otherwise the user has to choose one.
    MergeDialog(const QString &currentBranch, const QList<MergeSource> &sources, bool hasSuggestion, QWidget *parent);

    MergeSource source() const;
    MergeMode mode() const;

private:
    QList<MergeSource> m_sources;
    QComboBox *m_source;
    QRadioButton *m_mergeCommit;
    QRadioButton *m_squash;
};
