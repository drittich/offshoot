#pragma once

#include "repository/historyfilter.h"

#include <QDialog>

class QCheckBox;
class QDateEdit;
class QFormLayout;
class QLineEdit;

/// Asks which commits to show. What the dialog has no field for, such as the branches, stays as it was.
class FilterDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FilterDialog(const HistoryFilter &filter, QWidget *parent = nullptr);

    /// The filter as it is now filled in.
    HistoryFilter filter() const;

private:
    struct DateField {
        QCheckBox *enabled;
        QDateEdit *date;
        QDate value() const;
    };

    QLineEdit *addText(QFormLayout *form, const QString &name, const QString &label, const QString &value);
    DateField addDate(QFormLayout *form, const QString &name, const QString &label, QDate value);

    HistoryFilter m_original;
    QLineEdit *m_message;
    QLineEdit *m_author;
    QLineEdit *m_id;
    QLineEdit *m_path;
    DateField m_since;
    DateField m_until;
};
