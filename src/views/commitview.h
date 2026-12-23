#pragma once

#include <QTextBrowser>

/// Shows one commit's full details.
class CommitView : public QTextBrowser
{
    Q_OBJECT

public:
    explicit CommitView(QWidget *parent = nullptr);
};
