#include "windows/actiondialogs.h"

#include "windows/mainwindow.h"

#include <KLocalizedString>

#include <QMessageBox>
#include <QPushButton>

void openActionDialog(MainWindow *window, QDialog *dialog)
{
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(window, &MainWindow::repositoryChanged, dialog, &QDialog::reject);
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
