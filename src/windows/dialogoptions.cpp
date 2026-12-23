#include "windows/dialogoptions.h"

#include <QLabel>
#include <QListWidget>
#include <QRadioButton>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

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

void addItemList(QVBoxLayout *layout, const QString &name, const QString &heading, const QStringList &items)
{
    auto *list = new QListWidget;
    list->setObjectName(name);
    list->setAccessibleName(heading);
    list->setUniformItemSizes(true);
    list->addItems(items);
    // Room for a few lines. Longer lists scroll.
    const qsizetype lines = std::clamp<qsizetype>(items.size(), 2, 6);
    list->setMinimumHeight(int(lines + 1) * list->fontMetrics().lineSpacing());
    layout->addWidget(createText(heading));
    layout->addWidget(list, 1);
}
