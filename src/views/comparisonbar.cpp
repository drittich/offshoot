#include "views/comparisonbar.h"

#include <KLocalizedString>
#include <KSqueezedTextLabel>

#include <QAction>
#include <QGridLayout>
#include <QToolButton>

ComparisonBar::ComparisonBar(QAction *swap, QAction *stop, QWidget *parent)
    : QWidget(parent)
    , m_base(new KSqueezedTextLabel)
    , m_target(new KSqueezedTextLabel)
{
    auto *layout = new QGridLayout(this);
    layout->setContentsMargins(6, 3, 6, 3);
    layout->setVerticalSpacing(0);
    layout->setColumnStretch(1, 1);
    const auto addSide = [layout](int row, const QString &heading, KSqueezedTextLabel *name, const QString &objectName) {
        name->setObjectName(objectName);
        name->setTextFormat(Qt::PlainText);
        name->setTextElideMode(Qt::ElideRight);
        name->setAccessibleName(heading);
        layout->addWidget(new QLabel(heading), row, 0);
        layout->addWidget(name, row, 1);
    };
    addSide(0, i18nc("@label the first side of a comparison", "Base (A):"), m_base, QStringLiteral("comparisonBase"));
    addSide(1, i18nc("@label the second side of a comparison", "Target (B):"), m_target, QStringLiteral("comparisonTarget"));

    int column = 2;
    for (const auto &[action, objectName] : {std::pair(swap, QStringLiteral("swapSides")), std::pair(stop, QStringLiteral("stopComparing"))}) {
        auto *button = new QToolButton;
        button->setObjectName(objectName);
        button->setDefaultAction(action);
        button->setAutoRaise(true);
        layout->addWidget(button, 0, column++, 2, 1);
    }
}

void ComparisonBar::setSides(const QString &base, const QString &target)
{
    m_base->setText(base);
    m_target->setText(target);
}
