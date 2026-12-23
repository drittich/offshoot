#pragma once

#include <QWidget>

class QLabel;
class QLineEdit;

/// Asks for a line number.
class GoToLineBar : public QWidget
{
    Q_OBJECT

public:
    GoToLineBar();

    /// Shows the bar, ready to type.
    void open();
    void close();
    /// Explains why the line can't be shown.
    void setMessage(const QString &message);

Q_SIGNALS:
    void lineChosen(int number);
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    QLineEdit *m_field;
    QLabel *m_message;
};
