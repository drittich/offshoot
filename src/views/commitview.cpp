#include "views/commitview.h"

#include <KLocalizedString>

#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QLocale>
#include <QRegularExpression>
#include <QScrollBar>

namespace
{
constexpr QLatin1String commitScheme("commit");

QString link(const QString &target, const QString &text)
{
    return QStringLiteral("<a href=\"%1\">%2</a>").arg(target.toHtmlEscaped(), text.toHtmlEscaped());
}

/// The length of a web address once the punctuation that belongs to the sentence around it is gone.
qsizetype addressLength(QStringView address)
{
    while (!address.isEmpty()) {
        const QChar last = address.back();
        const bool unmatchedBracket = (last == u')' && address.count(u'(') < address.count(u')')) || (last == u']' && address.count(u'[') < address.count(u']'));
        if (!unmatchedBracket && !QStringView(u".,;:!?'*").contains(last)) {
            break;
        }
        address.chop(1);
    }
    return address.size();
}

/// Escapes a message for display, with its web addresses as links.
QString messageHtml(const QString &message)
{
    static const QRegularExpression webAddress(QStringLiteral(R"(\bhttps?://[^\s<>"]+)"), QRegularExpression::CaseInsensitiveOption);
    QString html;
    qsizetype done = 0;
    for (const QRegularExpressionMatch &match : webAddress.globalMatch(message)) {
        const QString address = match.captured().first(addressLength(match.capturedView()));
        html += message.sliced(done, match.capturedStart() - done).toHtmlEscaped();
        html += link(address, address);
        done = match.capturedStart() + address.size();
    }
    return html + message.sliced(done).toHtmlEscaped();
}

QString row(const QString &label, const QString &valueHtml)
{
    return QStringLiteral("<tr><td style=\"padding-right: 12px\">%1</td><td>%2</td></tr>").arg(label.toHtmlEscaped(), valueHtml);
}

QString paragraph(const QString &html)
{
    return QStringLiteral("<div>%1</div>").arg(html);
}
}

CommitView::CommitView(QWidget *parent)
    : QTextBrowser(parent)
{
    setObjectName(QStringLiteral("commitView"));
    setAccessibleName(i18n("Commit details"));
    setPlaceholderText(i18n("Select a commit to see its details."));
    setFrameShape(QFrame::NoFrame);
    document()->setDocumentMargin(10);
    setOpenLinks(false);
    connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == commitScheme) {
            Q_EMIT commitActivated(url.path());
        } else {
            QDesktopServices::openUrl(url);
        }
    });
}

void CommitView::showCommit(const std::shared_ptr<Repository> &repository, const Commit &commit, const QList<Commit> &children)
{
    const bool sameCommit = m_commit && m_commit->id == commit.id && m_repository == repository;
    m_repository = repository;
    m_commit = commit;
    m_children.clear();
    for (const Commit &child : children) {
        m_children << child.id;
    }
    m_loadingContainingRefs.cancel();
    m_loadingNearestTag.cancel();
    if (!sameCommit) {
        m_details.reset();
        m_containingRefs.reset();
        m_nearestTag.reset();
        verticalScrollBar()->setValue(0);
    }
    render();

    m_loadingDetails = m_repository->loadCommitDetails(commit.id, [this](const std::expected<CommitDetails, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_details = *result;
        render();
        loadRefs();
    });
}

void CommitView::clearCommit()
{
    m_loadingDetails.cancel();
    m_loadingContainingRefs.cancel();
    m_loadingNearestTag.cancel();
    m_repository.reset();
    m_commit.reset();
    clear();
}

void CommitView::loadRefs()
{
    m_loadingContainingRefs = m_repository->loadContainingRefs(m_commit->id, [this](const std::expected<ContainingRefs, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_containingRefs = *result;
        render();
    });
    m_loadingNearestTag = m_repository->loadNearestTag(m_commit->id, [this](const std::expected<NearestTag, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
            return;
        }
        m_nearestTag = *result;
        render();
    });
}

QString CommitView::personText(const Person &person)
{
    return QStringLiteral("%1 <%2>").arg(person.name, person.email);
}

QString CommitView::dateText(const QDateTime &date)
{
    return QLocale().toString(date, QLocale::LongFormat);
}

QString CommitView::commitLinks(const QStringList &ids) const
{
    QStringList links;
    for (const QString &id : ids) {
        links << link(commitScheme + u':' + id, id.first(m_commit->shortId.size()));
    }
    return links.join(QStringLiteral(", "));
}

void CommitView::render()
{
    if (!m_commit) {
        return;
    }
    QString html = QStringLiteral("<table cellspacing=\"0\" cellpadding=\"1\">");
    html += row(i18n("Author:"), (m_details ? personText(m_details->author) : m_commit->author).toHtmlEscaped());
    if (m_details && m_details->committer != m_details->author) {
        html += row(i18n("Committer:"), personText(m_details->committer).toHtmlEscaped());
    }
    html += row(i18n("Author date:"), dateText(m_commit->authorDate).toHtmlEscaped());
    if (m_details) {
        html += row(i18n("Commit date:"), dateText(m_details->commitDate).toHtmlEscaped());
    }
    html += row(i18n("Commit hash:"), m_commit->id);
    if (!m_commit->parents.isEmpty()) {
        html += row(i18np("Parent:", "Parents:", m_commit->parents.size()), commitLinks(m_commit->parents));
    }
    if (!m_children.isEmpty()) {
        html += row(i18np("Child:", "Children:", m_children.size()), commitLinks(m_children));
    }
    html += QStringLiteral("</table>");

    html += QStringLiteral(
                "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"10\" style=\"margin-top: 10px; margin-bottom: 10px\">"
                "<tr><td bgcolor=\"%1\" style=\"white-space: pre-wrap\">%2</td></tr></table>")
                .arg(palette().color(QPalette::AlternateBase).name(), messageHtml(m_details ? m_details->message : m_commit->subject));

    if (m_containingRefs) {
        const auto refs = [](const QStringList &names) {
            return names.join(QStringLiteral(", ")).toHtmlEscaped();
        };
        html += paragraph(m_containingRefs->branches.isEmpty() ? i18n("Contained in no branch")
                                                               : i18n("Contained in branches: %1", refs(m_containingRefs->branches)));
        html += paragraph(m_containingRefs->tags.isEmpty() ? i18n("Contained in no tag") : i18n("Contained in tags: %1", refs(m_containingRefs->tags)));
    }
    if (m_nearestTag) {
        const QString name = m_nearestTag->name.toHtmlEscaped();
        if (name.isEmpty()) {
            html += paragraph(i18n("Derives from no tag"));
        } else if (m_nearestTag->distance == 0) {
            html += paragraph(i18n("Derives from tag: %1", name));
        } else {
            html += paragraph(i18np("Derives from tag: %2 + %1 commit", "Derives from tag: %2 + %1 commits", m_nearestTag->distance, name));
        }
    }

    // Later parts arrive while the user may already be reading.
    const int scrollPosition = verticalScrollBar()->value();
    setHtml(html);
    verticalScrollBar()->setValue(scrollPosition);
}

void CommitView::changeEvent(QEvent *event)
{
    QTextBrowser::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        render();
    }
}

void CommitView::contextMenuEvent(QContextMenuEvent *event)
{
    if (m_commit) {
        Q_EMIT contextMenuRequested(event->globalPos());
    }
}
