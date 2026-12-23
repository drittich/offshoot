#include "windows/transferdialog.h"

#include "git/transfer.h"

#include <KLocalizedString>

#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBlock>
#include <QVBoxLayout>

TransferDialog::TransferDialog(const QString &title, const std::shared_ptr<Transfer> &transfer, QWidget *parent)
    : QDialog(parent)
    , m_transfer(transfer)
    , m_message(new QLabel(title))
    , m_output(new QPlainTextEdit)
{
    setObjectName(QStringLiteral("transferDialog"));
    setWindowTitle(title);

    m_message->setObjectName(QStringLiteral("transferMessage"));
    m_message->setTextFormat(Qt::PlainText);
    m_message->setWordWrap(true);

    auto *busy = new QProgressBar;
    busy->setRange(0, 0); // Git's output has the numbers, if there are any.
    busy->setAccessibleName(title);

    m_output->setObjectName(QStringLiteral("transferOutput"));
    m_output->setAccessibleName(i18n("Git command and its output"));
    m_output->setReadOnly(true);
    m_output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_output->setMaximumBlockCount(10000);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    m_cancel = buttons->button(QDialogButtonBox::Cancel);
    m_cancel->setObjectName(QStringLiteral("transferCancel"));
    connect(buttons, &QDialogButtonBox::rejected, this, &TransferDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(m_message);
    layout->addWidget(busy);
    layout->addWidget(m_output, 1);
    layout->addWidget(buttons);
    resize(700, 350);
    m_cancel->setFocus();

    connect(transfer.get(), &Transfer::commandStarted, this, [this](const QString &command) {
        showLine(command, false);
    });
    connect(transfer.get(), &Transfer::lineReceived, this, &TransferDialog::showLine);
    connect(transfer.get(), &Transfer::cancelled, this, [this] {
        m_message->setText(i18n("Cancelling…"));
        m_cancel->setEnabled(false);
    });
}

void TransferDialog::reject()
{
    // Stay open until Git has really ended.
    m_transfer->cancel();
}

void TransferDialog::showLine(const QString &line, bool isProgress)
{
    QScrollBar *scrollBar = m_output->verticalScrollBar();
    const bool followsEnd = scrollBar->value() == scrollBar->maximum();
    if (m_replacesLastLine) {
        QTextCursor cursor(m_output->document()->lastBlock());
        cursor.select(QTextCursor::BlockUnderCursor);
        cursor.removeSelectedText();
    }
    m_replacesLastLine = isProgress;
    m_output->appendPlainText(line);
    if (followsEnd) {
        scrollBar->setValue(scrollBar->maximum());
    }
}
