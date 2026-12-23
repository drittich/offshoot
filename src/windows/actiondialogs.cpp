#include "windows/actiondialogs.h"

#include "windows/dialogoptions.h"
#include "windows/mainwindow.h"
#include "windows/windowsizes.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

#include <utility>

namespace
{
/// Lets Tab stop only at the chosen one of several radio buttons, wherever it comes from. Qt itself does so only once one of
/// them has had the focus. Before that, Tab can stop at another one and then leave the chosen one out.
void tabToChosenOptions(const QDialog *dialog)
{
    const QList<QRadioButton *> options = dialog->findChildren<QRadioButton *>();
    for (QRadioButton *option : options) {
        const auto choose = [option] {
            const QList<QRadioButton *> choices = option->parentWidget()->findChildren<QRadioButton *>(Qt::FindDirectChildrenOnly);
            for (QRadioButton *choice : choices) {
                choice->setFocusPolicy(choice == option ? Qt::StrongFocus : Qt::ClickFocus);
            }
        };
        if (option->isChecked()) {
            choose();
        }
        QObject::connect(option, &QRadioButton::toggled, option, [choose](bool isChosen) {
            if (isChosen) {
                choose();
            }
        });
    }
}
}

void openActionDialog(MainWindow *window, QDialog *dialog)
{
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(window, &MainWindow::repositoryChanged, dialog, &QDialog::reject);
    tabToChosenOptions(dialog);
    if (!qobject_cast<QMessageBox *>(dialog)) { // It sizes itself.
        keepContentsVisible(dialog);
    }
    dialog->open();
}

void confirmAction(MainWindow *window, const Confirmation &confirmation, const std::function<void()> &confirmed, QWidget *origin)
{
    auto *dialog = new QDialog(origin ? origin : window);
    dialog->setObjectName(QStringLiteral("confirmation"));
    dialog->setWindowTitle(confirmation.title.isEmpty() ? i18nc("@title:window", "Confirm") : confirmation.title);

    auto *layout = new QVBoxLayout(dialog);
    auto *top = new QHBoxLayout;
    auto *symbol = new QLabel;
    const int symbolSize = dialog->style()->pixelMetric(QStyle::PM_LargeIconSize);
    symbol->setPixmap(dialog->style()->standardIcon(QStyle::SP_MessageBoxWarning).pixmap(symbolSize));
    top->addWidget(symbol, 0, Qt::AlignTop);
    auto *text = new QVBoxLayout;
    QLabel *question = createText(confirmation.question);
    QFont font = question->font();
    font.setBold(true);
    question->setFont(font);
    text->addWidget(question);
    text->addWidget(createText(confirmation.consequences));
    top->addLayout(text, 1);
    layout->addLayout(top);

    QList<Confirmation::Items> lists = confirmation.lists;
    lists.prepend({.name = QStringLiteral("confirmationItems"), .heading = {}, .items = confirmation.items});
    lists.removeIf([](const Confirmation::Items &list) {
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
    for (const Confirmation::Items &list : std::as_const(lists)) {
        addItemList(listLayout, list.name, list.heading, list.items);
    }
    layout->addStretch();

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    QPushButton *proceed = buttons->addButton(confirmation.button, QDialogButtonBox::AcceptRole);
    proceed->setObjectName(QStringLiteral("confirmButton"));
    proceed->setIcon(QIcon::fromTheme(confirmation.icon));
    proceed->setAutoDefault(false);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(dialog, &QDialog::accepted, window, confirmed);
    layout->addWidget(buttons);

    dialog->setMinimumWidth(textWidth(dialog, 80));
    QPushButton *cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setDefault(true);
    cancel->setFocus();
    openActionDialog(window, dialog);
}
