#pragma once

#include <QByteArray>
#include <QWidget>

#include <optional>

class QLabel;

/// Shows an image, or two versions of one side by side, scaled down where they don't fit.
class ImageView : public QWidget
{
    Q_OBJECT

public:
    ImageView();

    /// Whether files with this name can be shown, as long as their contents are intact.
    static bool canShow(const QByteArray &path);

    /// Shows the contents of image files. A side that is not set doesn't exist. False if nothing could be read.
    bool setImages(const std::optional<QByteArray> &before, const std::optional<QByteArray> &after);
    /// Shows a single image, without saying that it changed.
    bool setImage(const QByteArray &contents);
    void clear();

private:
    class Picture;

    struct Side {
        QWidget *panel;
        QLabel *caption;
        Picture *picture;
    };
    Side createSide(const QString &name);
    static bool show(const Side &side, const std::optional<QByteArray> &contents, const QString &title);

    Side m_before;
    Side m_after;
};
