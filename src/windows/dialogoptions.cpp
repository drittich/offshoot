#include "windows/dialogoptions.h"

#include <QLabel>
#include <QRadioButton>
#include <QStyle>
#include <QVBoxLayout>

QLabel *createText(const QString &text)
{
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QRadioButton *addOption(QVBoxLayout *layout, const QString &name, const QString &text, const QString &explanation)
{
    auto *option = new QRadioButton(text);
    option->setObjectName(name);
    option->setAccessibleDescription(explanation);
    QLabel *label = createText(explanation);
    label->setIndent(option->style()->pixelMetric(QStyle::PM_ExclusiveIndicatorWidth) + option->style()->pixelMetric(QStyle::PM_RadioButtonLabelSpacing));
    layout->addWidget(option);
    layout->addWidget(label);
    return option;
}
