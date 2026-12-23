#pragma once

#include <QTextDocument>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

/// Finds text in a view. It keeps the last search while it is hidden.
class FindBar : public QWidget
{
    Q_OBJECT

public:
    explicit FindBar(QPlainTextEdit *view);

    /// Shows the bar, ready to type, with the selected text if there is some.
    void open();
    bool hasSearch() const;
    void findNext();
    void findPrevious();

Q_SIGNALS:
    void closed();

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    /// Selects the next match from @p from on, starting again at the other end if there is none.
    void find(const QTextCursor &from, QTextDocument::FindFlags flags);
    void close();

    QPlainTextEdit *m_view;
    QLineEdit *m_field;
    QLabel *m_message;
};
