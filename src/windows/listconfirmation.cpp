#include "windows/listconfirmation.h"

#include "windows/actiondialogs.h"
#include "windows/dialogoptions.h"
#include "windows/mainwindow.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

void confirmLists(MainWindow *window, const ListConfirmation &confirmation, const std::function<void()> &confirmed)
{
    auto *dialog = new QDialog(window);
    dialog->setObjectName(QStringLiteral("listConfirmation"));
    dialog->setWindowTitle(confirmation.title);

    auto *layout = new QVBoxLayout(dialog);
    QLabel *question = createText(confirmation.question);
    QFont font = question->font();
    font.setBold(true);
    question->setFont(font);
    layout->addWidget(question);
    layout->addWidget(createText(confirmation.consequences));

    QList<ListConfirmation::Items> lists = confirmation.lists;
    lists.removeIf([](const ListConfirmation::Items &list) {
        return list.items.isEmpty();
    });
    QVBoxLayout *listLayout = layout;
    // The buttons must stay on the screen.
    if (constexpr qsizetype maximumLists = 3; lists.size() > maximumLists) {
        auto *area = new QScrollArea;
        auto *content = new QWidget;
        listLayout = new QVBoxLayout(content);
        listLayout->setContentsMargins({});
        area->setWidget(content);
        area->setWidgetResizable(true);
        area->setFrameShape(QFrame::NoFrame);
        area->setMinimumHeight(20 * dialog->fontMetrics().lineSpacing());
        layout->addWidget(area, 1);
    }
    for (const ListConfirmation::Items &list : std::as_const(lists)) {
        addItemList(listLayout, list.name, list.heading, list.items);
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    QPushButton *proceed = buttons->addButton(confirmation.button, QDialogButtonBox::AcceptRole);
    proceed->setObjectName(QStringLiteral("confirmButton"));
    proceed->setIcon(QIcon::fromTheme(confirmation.icon));
    proceed->setAutoDefault(false);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(dialog, &QDialog::accepted, window, confirmed);
    layout->addWidget(buttons);

    dialog->setMinimumWidth(80 * dialog->fontMetrics().averageCharWidth());
    QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setDefault(true);
    cancel->setFocus();
    openActionDialog(window, dialog);
}
