#include "views/filecontents.h"

#include "repository/pathtext.h"
#include "views/fileviewer.h"

#include <KLocalizedString>

namespace
{
/// Files over this many bytes are only described.
constexpr qsizetype sizeLimit = 50 * 1024 * 1024;
}

FileContents::FileContents(FileViewer *viewer)
    : QObject(viewer)
    , m_viewer(viewer)
{
    connect(m_viewer, &FileViewer::loadLargeRequested, this, [this] {
        m_viewer->showFile(m_path, m_contents, true);
    });
}

void FileContents::clear()
{
    m_loading.cancel();
    m_contents.clear();
    m_viewer->clear();
}

void FileContents::show(const std::shared_ptr<Repository> &repository, const TreeFile &file)
{
    clear();
    m_path = file.path;
    if (file.kind == TreeFile::Kind::Submodule) {
        m_viewer->showNotice(i18n("This is a submodule at commit %1.", QString::fromLatin1(file.id)));
        return;
    }
    m_loading = repository->loadBlob(file.id, sizeLimit, [this, kind = file.kind](const std::expected<std::optional<QByteArray>, GitError> &result) {
        if (!result) {
            Q_EMIT loadFailed(result.error());
        } else if (!*result) {
            m_viewer->showNotice(i18n("This file is too large to be shown."));
        } else if (kind == TreeFile::Kind::SymbolicLink) {
            m_viewer->showNotice(i18n("This is a symbolic link to %1.", pathText(**result)));
        } else {
            m_contents = **result;
            m_viewer->showFile(m_path, m_contents);
        }
    });
}
