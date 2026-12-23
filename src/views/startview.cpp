#include "views/startview.h"

#include <KLocalizedString>

#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace
{
constexpr int rootRole = Qt::UserRole;
constexpr int columnCharacters = 90;
}

StartView::StartView(QWidget *parent)
    : QWidget(parent)
    , m_heading(new QLabel(i18nc("@title", "Recent Repositories")))
    , m_list(new QListWidget)
    , m_hint(new QLabel(i18n("No repository is open.\nChoose Open Repository from the Repository menu to start.")))
{
    QFont headingFont = m_heading->font();
    headingFont.setPointSizeF(headingFont.pointSizeF() * 1.4);
    m_heading->setFont(headingFont);
    m_heading->setBuddy(m_list);

    m_list->setObjectName(QStringLiteral("recentRepositories"));
    m_list->setAccessibleName(m_heading->text());
    const int iconSize = style()->pixelMetric(QStyle::PM_LargeIconSize);
    m_list->setIconSize({iconSize, iconSize});
    m_list->setTextElideMode(Qt::ElideMiddle);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setAlternatingRowColors(true);

    m_hint->setAlignment(Qt::AlignCenter);
    m_hint->setWordWrap(true);

    auto *column = new QWidget;
    column->setMaximumWidth(columnCharacters * column->fontMetrics().averageCharWidth());
    auto *columnLayout = new QVBoxLayout(column);
    columnLayout->addWidget(m_heading);
    columnLayout->addWidget(m_list, 1);
    columnLayout->addWidget(m_hint);

    // The column takes all the width up to its maximum, then stays centred.
    auto *layout = new QHBoxLayout(this);
    layout->addStretch(1);
    layout->addWidget(column, 1000);
    layout->addStretch(1);

    setFocusProxy(m_list);
    connect(m_list, &QListWidget::itemActivated, this, [this](const QListWidgetItem *item) {
        Q_EMIT repositoryChosen(item->data(rootRole).toString());
    });
    setRepositories({});
}

void StartView::setRepositories(const QStringList &roots)
{
    m_list->clear();
    for (const QString &root : roots) {
        auto *item = new QListWidgetItem(QIcon::fromTheme(QStringLiteral("folder-git"), QIcon::fromTheme(QStringLiteral("folder"))),
                                         QFileInfo(root).fileName() + QLatin1Char('\n') + root,
                                         m_list);
        item->setData(rootRole, root);
        item->setToolTip(root);
    }
    m_list->setCurrentRow(0);
    m_heading->setVisible(!roots.isEmpty());
    m_list->setVisible(!roots.isEmpty());
    m_hint->setVisible(roots.isEmpty());
}
