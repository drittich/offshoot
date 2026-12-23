#include "views/commitview.h"

#include <KLocalizedString>

CommitView::CommitView(QWidget *parent)
    : QTextBrowser(parent)
{
    setObjectName(QStringLiteral("commitView"));
    setAccessibleName(i18n("Commit details"));
    setOpenLinks(false);
    setFrameShape(QFrame::NoFrame);
    setPlaceholderText(i18n("Select a commit to see its details."));
}
