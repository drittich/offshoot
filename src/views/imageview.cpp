#include "views/imageview.h"

#include <KLocalizedString>

#include <QBuffer>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace
{
/// Common image formats. Qt's plugins read others too, but some of those run external programs or show documents.
constexpr std::array formats{"png",  "jpg",  "jpeg", "gif", "bmp",  "ico",  "icns", "webp",
                             "tif",  "tiff", "avif", "jxl", "heic", "heif", "jp2",  "tga"};

bool isKnownFormat(const QByteArray &format)
{
    return std::ranges::any_of(formats, [&format](const char *known) { return format == known; });
}

QImage read(const QByteArray &contents)
{
    QBuffer buffer;
    buffer.setData(contents);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setAutoTransform(true);
    // The format comes from the contents, whatever the file is called.
    return isKnownFormat(reader.format()) ? reader.read() : QImage();
}

/// The usual pattern behind transparent parts, so that both light and dark images can be seen.
QPixmap checkerboard()
{
    constexpr int size = 8;
    QPixmap tile(2 * size, 2 * size);
    tile.fill(Qt::white);
    QPainter painter(&tile);
    painter.fillRect(0, 0, size, size, QColor(0xd0, 0xd0, 0xd0));
    painter.fillRect(size, size, size, size, QColor(0xd0, 0xd0, 0xd0));
    return tile;
}
}

class ImageView::Picture : public QWidget
{
public:
    void setImage(const QImage &image)
    {
        m_image = QPixmap::fromImage(image);
        update();
    }

    QSize sizeHint() const override
    {
        return m_image.size();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_image.isNull()) {
            return;
        }
        const QSize size = m_image.width() <= width() && m_image.height() <= height() ? m_image.size() : m_image.size().scaled(this->size(), Qt::KeepAspectRatio);
        QRect area(QPoint(), size.expandedTo({1, 1}));
        area.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (m_image.hasAlpha()) {
            painter.drawTiledPixmap(area, checkerboard());
        }
        painter.drawPixmap(area, m_image);
    }

private:
    QPixmap m_image;
};

ImageView::ImageView()
    : m_before(createSide(QStringLiteral("Before")))
    , m_after(createSide(QStringLiteral("After")))
{
    auto *layout = new QHBoxLayout(this);
    layout->addWidget(m_before.panel, 1);
    layout->addWidget(m_after.panel, 1);
}

ImageView::Side ImageView::createSide(const QString &name)
{
    const Side side{.panel = new QWidget, .caption = new QLabel, .picture = new Picture};
    side.caption->setObjectName(QStringLiteral("caption") + name);
    side.caption->setAlignment(Qt::AlignCenter);
    side.caption->setWordWrap(true);
    side.picture->setObjectName(QStringLiteral("image") + name);
    side.picture->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *layout = new QVBoxLayout(side.panel);
    layout->setContentsMargins({});
    layout->addWidget(side.caption);
    layout->addWidget(side.picture, 1);
    return side;
}

bool ImageView::canShow(const QByteArray &path)
{
    const qsizetype dot = path.lastIndexOf('.');
    return dot >= 0 && isKnownFormat(path.sliced(dot + 1).toLower());
}

bool ImageView::show(const Side &side, const std::optional<QByteArray> &contents, const QString &title)
{
    const QImage image = contents ? read(*contents) : QImage();
    side.picture->setImage(image);
    side.picture->setVisible(!image.isNull());
    side.panel->setVisible(contents.has_value());
    const QString size = image.isNull() ? i18n("This image can't be shown.") : i18n("%1 × %2 pixels", image.width(), image.height());
    side.caption->setText(title.isEmpty() ? size : i18nc("before or after, size of an image", "%1: %2", title, size));
    side.picture->setAccessibleName(side.caption->text());
    return !image.isNull();
}

bool ImageView::setImages(const std::optional<QByteArray> &before, const std::optional<QByteArray> &after)
{
    const bool showsBefore = show(m_before, before, after ? i18nc("the old version of an image", "Before") : i18nc("an image", "Deleted"));
    const bool showsAfter = show(m_after, after, before ? i18nc("the new version of an image", "After") : i18nc("an image", "Added"));
    return showsBefore || showsAfter;
}

bool ImageView::setImage(const QByteArray &contents)
{
    show(m_before, {}, {});
    return show(m_after, contents, {});
}

void ImageView::clear()
{
    setImages({}, {});
}
