#pragma once

#include <QDialog>

#include <memory>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class Transfer;

/**
 * Shows the output of a running network operation, with a Cancel button.
 *
 * It isn't modal, so that the window stays usable meanwhile. Closing it cancels the operation. The owner deletes it when the operation has ended.
 */
class TransferDialog : public QDialog
{
    Q_OBJECT

public:
    /// @p title says what is happening, such as "Fetching from “origin”".
    TransferDialog(const QString &title, const std::shared_ptr<Transfer> &transfer, QWidget *parent);

    void reject() override;

private:
    void showLine(const QString &line, bool isProgress);

    std::shared_ptr<Transfer> m_transfer;
    QLabel *m_message;
    QPlainTextEdit *m_output;
    QPushButton *m_cancel;
    /// Whether the last line shown is to be replaced by the next.
    bool m_replacesLastLine = false;
};
