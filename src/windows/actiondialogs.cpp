#include "windows/actiondialogs.h"

#include "windows/mainwindow.h"
#include "windows/windowsizes.h"

#include <KLocalizedString>

#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>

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
    constexpr qsizetype maximumItems = 10;
    constexpr int maximumItemCharacters = 80;

    QString details = confirmation.consequences;
    if (!confirmation.items.isEmpty()) {
        details += QLatin1Char('\n');
    }
    for (const QString &item : confirmation.items.first(qMin(maximumItems, confirmation.items.size()))) {
        details += QStringLiteral("\n• ") + (item.size() > maximumItemCharacters ? item.first(maximumItemCharacters) + QStringLiteral("…") : item);
    }
    if (const qsizetype more = confirmation.items.size() - maximumItems; more > 0) {
        details += QLatin1Char('\n') + i18np("and %1 more", "and %1 more", more);
    }

    auto *box = new QMessageBox(QMessageBox::Warning, i18nc("@title:window", "Confirm"), confirmation.question, QMessageBox::Cancel, origin ? origin : window);
    box->setObjectName(QStringLiteral("confirmation"));
    // A desktop's own message box might choose another default button.
    box->setOption(QMessageBox::Option::DontUseNativeDialog);
    box->setTextFormat(Qt::PlainText);
    box->setInformativeText(details);
    QPushButton *proceed = box->addButton(confirmation.button, QMessageBox::AcceptRole);
    proceed->setObjectName(QStringLiteral("confirmButton"));
    proceed->setIcon(QIcon::fromTheme(confirmation.icon));
    box->setDefaultButton(QMessageBox::Cancel);
    box->setEscapeButton(QMessageBox::Cancel);
    QObject::connect(proceed, &QPushButton::clicked, window, confirmed);
    openActionDialog(window, box);
}
