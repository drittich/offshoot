#pragma once

#include <QWidget>

class KSqueezedTextLabel;
class QAction;

/// Says which two states of the repository are compared, and which of them is the base.
class ComparisonBar : public QWidget
{
    Q_OBJECT

public:
    /// The bar has a button for each action.
    ComparisonBar(QAction *swap, QAction *stop, QWidget *parent = nullptr);

    void setSides(const QString &base, const QString &target);

private:
    KSqueezedTextLabel *m_base;
    KSqueezedTextLabel *m_target;
};
