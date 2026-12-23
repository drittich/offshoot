#include "windows/dialogoptions.h"

#include <KLocalizedString>

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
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
    list->setAccessibleName(heading.isEmpty() ? i18n("What is affected") : heading);
    // Long names and subjects can be scrolled to their end.
    list->setTextElideMode(Qt::ElideNone);
    list->addItems(items);
    // Room for a few lines. Longer lists scroll.
    const qsizetype lines = std::clamp<qsizetype>(items.size(), 2, 6);
    list->setMinimumHeight(int(lines + 1) * list->fontMetrics().lineSpacing());
    if (!heading.isEmpty()) {
        layout->addWidget(createText(heading));
    }
    layout->addWidget(list, 1);
}

QDialogButtonBox *createButtons(QDialog *dialog, const QString &acceptText, const QString &acceptIcon)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QPushButton *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setObjectName(QStringLiteral("acceptButton"));
    if (!acceptText.isEmpty()) {
        accept->setText(acceptText);
    }
    if (!acceptIcon.isEmpty()) {
        accept->setIcon(QIcon::fromTheme(acceptIcon));
    }
    return buttons;
}
