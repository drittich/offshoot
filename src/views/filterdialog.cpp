#include "views/filterdialog.h"

#include <KLocalizedString>

#include <QCheckBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>

FilterDialog::FilterDialog(const HistoryFilter &filter, QWidget *parent)
    : QDialog(parent)
    , m_original(filter)
{
    setObjectName(QStringLiteral("filterDialog"));
    setWindowTitle(i18nc("@title:window", "Filter Commits"));

    auto *form = new QFormLayout(this);
    m_message = addText(form, QStringLiteral("filterMessage"), i18nc("@label:textbox", "&Message contains:"), filter.message);
    m_author = addText(form, QStringLiteral("filterAuthor"), i18nc("@label:textbox", "&Author contains:"), filter.author);
    m_author->setPlaceholderText(i18n("Name or email address"));
    m_id = addText(form, QStringLiteral("filterId"), i18nc("@label:textbox", "&SHA starts with:"), filter.id);
    m_path = addText(form, QStringLiteral("filterPath"), i18nc("@label:textbox", "&Path:"), QFile::decodeName(filter.path));
    m_path->setPlaceholderText(i18n("File or folder, from the repository's root"));
    m_since = addDate(form, QStringLiteral("filterSince"), i18nc("@option:check first date", "&From:"), filter.since);
    m_until = addDate(form, QStringLiteral("filterUntil"), i18nc("@option:check last date", "&Up to:"), filter.until);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(i18nc("@action:button", "Filter"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    form->addRow(buttons);

    const int width = 70 * fontMetrics().averageCharWidth();
    resize(width, sizeHint().height());
}

HistoryFilter FilterDialog::filter() const
{
    HistoryFilter filter = m_original;
    filter.message = m_message->text().trimmed();
    filter.author = m_author->text().trimmed();
    filter.id = m_id->text().trimmed().toLower();
    if (m_path->text() != QFile::decodeName(m_original.path)) {
        // Otherwise a path that isn't valid text would lose its exact bytes.
        filter.path = QFile::encodeName(m_path->text().trimmed());
    }
    filter.since = m_since.value();
    filter.until = m_until.value();
    return filter;
}

QDate FilterDialog::DateField::value() const
{
    return enabled->isChecked() ? date->date() : QDate();
}

QLineEdit *FilterDialog::addText(QFormLayout *form, const QString &name, const QString &label, const QString &value)
{
    auto *edit = new QLineEdit(value);
    edit->setObjectName(name);
    edit->setClearButtonEnabled(true);
    form->addRow(label, edit);
    return edit;
}

FilterDialog::DateField FilterDialog::addDate(QFormLayout *form, const QString &name, const QString &label, QDate value)
{
    const DateField field{new QCheckBox(label), new QDateEdit(value.isValid() ? value : QDate::currentDate())};
    field.enabled->setObjectName(name + QStringLiteral("Enabled"));
    field.enabled->setChecked(value.isValid());
    field.date->setObjectName(name);
    field.date->setAccessibleName(KLocalizedString::removeAcceleratorMarker(label));
    field.date->setCalendarPopup(true);
    field.date->setEnabled(value.isValid());
    connect(field.enabled, &QCheckBox::toggled, field.date, &QWidget::setEnabled);
    form->addRow(field.enabled, field.date);
    return field;
}
