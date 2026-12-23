#include "views/quicksearch.h"

#include "views/revisionmodel.h"

#include <KLocalizedString>

#include <QKeyEvent>
#include <QTreeView>

#include <algorithm>
#include <chrono>

namespace
{
constexpr std::chrono::milliseconds pauseLength{2000};

bool isTyped(const QKeyEvent &event)
{
    const QString text = event.text();
    return !text.isEmpty() && !(event.modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        && std::ranges::all_of(text, [](QChar character) {
               return character.isPrint() || character.isSurrogate();
           });
}
}

QuickSearch::QuickSearch(QTreeView *view, const RevisionModel *model)
    : QLabel(view)
    , m_view(view)
    , m_model(model)
{
    setObjectName(QStringLiteral("quickSearch"));
    setTextFormat(Qt::PlainText);
    setFrameStyle(int(QFrame::StyledPanel) | int(QFrame::Raised));
    setAutoFillBackground(true);
    setMargin(4);
    hide();

    m_pause.setSingleShot(true);
    m_pause.setInterval(pauseLength);
    connect(&m_pause, &QTimer::timeout, this, &QWidget::hide);
    view->installEventFilter(this);
}

bool QuickSearch::hasText() const
{
    return !m_text.isEmpty();
}

void QuickSearch::findNext()
{
    find(m_view->currentIndex().row() + 1, 1);
}

void QuickSearch::findPrevious()
{
    find(m_view->currentIndex().row() - 1, -1);
}

void QuickSearch::reset()
{
    hide();
    setSearchText({});
}

void QuickSearch::setSearchText(const QString &text)
{
    const bool had = hasText();
    m_text = text;
    if (had != hasText()) {
        Q_EMIT hasTextChanged();
    }
}

bool QuickSearch::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_view) {
        if (event->type() == QEvent::KeyPress) {
            return handleKey(*static_cast<QKeyEvent *>(event));
        }
        if (event->type() == QEvent::Resize && isVisible()) {
            moveToCorner();
        }
        if (event->type() == QEvent::FocusOut) {
            hide();
        }
    }
    return QLabel::eventFilter(watched, event);
}

bool QuickSearch::handleKey(const QKeyEvent &event)
{
    if (isVisible() && event.key() == Qt::Key_Escape) {
        hide();
        return true;
    }
    if (isVisible() && event.key() == Qt::Key_Backspace) {
        const bool endsWithPair = m_text.size() > 1 && m_text.back().isLowSurrogate();
        setSearchText(m_text.chopped(endsWithPair ? 2 : 1));
        if (!hasText()) {
            hide();
            return true;
        }
    } else if (isTyped(event) && (isVisible() || event.key() != Qt::Key_Space)) {
        setSearchText(isVisible() ? m_text + event.text() : event.text());
    } else {
        return false;
    }
    find(m_view->currentIndex().row(), 1); // The commit found so far may still match.
    return true;
}

void QuickSearch::find(int start, int direction)
{
    // Uncommitted work has no subject or author to find.
    const int first = m_model->uncommittedRowCount();
    const int count = m_model->rowCount() - first;
    const int offset = start >= first ? start - first : direction > 0 ? 0 : count - 1;
    int found = -1;
    for (int step = 0; step < count; ++step) {
        const int row = first + ((offset + step * direction) % count + count) % count;
        const Commit &commit = m_model->commitAt(row);
        if (commit.subject.contains(m_text, Qt::CaseInsensitive) || commit.author.contains(m_text, Qt::CaseInsensitive)) {
            found = row;
            break;
        }
    }
    if (found >= 0) {
        const QModelIndex index = m_model->index(found, 0);
        m_view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        m_view->scrollTo(index);
    }
    setText(found >= 0 ? i18nc("@info:status text being searched for", "Search: %1", m_text)
                       : i18nc("@info:status text being searched for", "No match: %1", m_text));
    moveToCorner();
    show();
    m_pause.start();
}

void QuickSearch::moveToCorner()
{
    const QRect area = m_view->viewport()->geometry();
    resize(sizeHint().boundedTo(area.size()));
    move(area.right() - width() + 1, area.bottom() - height() + 1);
}
