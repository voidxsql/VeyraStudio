#pragma once

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

namespace Veyra {

/// Serves the latest composited playback frame to QML through image://preview.
/// The provider is written from the UI thread and read from Qt's render thread,
/// so the image is protected by a mutex.
class PreviewImageProvider : public QQuickImageProvider
{
public:
    PreviewImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    void setImage(const QImage &image)
    {
        QMutexLocker locker(&mutex_);
        image_ = image;
    }

    QImage requestImage(const QString &, QSize *size, const QSize &requestedSize) override
    {
        QImage image;
        {
            QMutexLocker locker(&mutex_);
            image = image_;
        }
        if (image.isNull()) {
            if (size) {
                *size = QSize(1, 1);
            }
            QImage empty(1, 1, QImage::Format_ARGB32);
            empty.fill(Qt::transparent);
            return empty;
        }
        if (requestedSize.isValid() && !requestedSize.isEmpty()) {
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        if (size) {
            *size = image.size();
        }
        return image;
    }

private:
    QMutex mutex_;
    QImage image_;
};

} // namespace Veyra
