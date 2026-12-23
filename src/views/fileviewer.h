#pragma once

#include "repository/diff.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QStackedLayout;
class TextView;

/// Shows one file's diff, or says in words what changed where text wouldn't help.
class FileViewer : public QWidget
{
    Q_OBJECT

public:
    explicit FileViewer(QWidget *parent = nullptr);

    void showDiff(const ChangedFile &file, const FileDiff &diff);
    void clear();

    /// The text, visible only while there is some to show.
    TextView *textView() const;

Q_SIGNALS:
    /// The user wants to see a diff that was too large to load by itself.
    void loadLargeRequested();

private:
    void showNotice(const QString &text);

    TextView *m_text;
    QWidget *m_noticePage;
    QLabel *m_notice;
    QPushButton *m_loadButton;
    QStackedLayout *m_layout;
};
