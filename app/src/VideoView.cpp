#include "VideoView.h"

#include <QPainter>
#include <QUrl>

#ifdef _WIN32
#include <objbase.h>
#endif

VideoView::VideoView(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(&timer_, &QTimer::timeout, this, &VideoView::step);
    timer_.setTimerType(Qt::PreciseTimer);
}

void VideoView::setSource(const QString& path)
{
    if (path == source_) return;
    source_ = path;
    error_.clear();
    frame_ = QImage();
    reader_.close();
    if (!path.isEmpty() && reader_.open(path, &error_)) {
        frame_ = reader_.next();
        timer_.start(int(1000.0 / qMax(1.0, reader_.fps())));
    } else {
        timer_.stop();
    }
    emit sourceChanged();
    emit playingChanged();
    update();
}

void VideoView::setPlaying(bool on)
{
    if (on == playing() || !reader_.isOpen()) return;
    if (on) timer_.start(int(1000.0 / qMax(1.0, reader_.fps())));
    else timer_.stop();
    emit playingChanged();
}

void VideoView::step()
{
    QImage f = reader_.next();
    if (f.isNull()) {          // the end: from the start again
        reader_.rewind();
        f = reader_.next();
    }
    if (!f.isNull()) {
        frame_ = f;
        update();
    }
}

void VideoView::paint(QPainter* painter)
{
    if (frame_.isNull()) return;
    const QSizeF fitted = QSizeF(frame_.size()).scaled(size(), Qt::KeepAspectRatio);
    const QRectF target((width() - fitted.width()) / 2, (height() - fitted.height()) / 2, fitted.width(), fitted.height());
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(target, frame_);
}

QImage VideoPosterProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
#ifdef _WIN32
    // This runs on a loader thread: Media Foundation needs COM there too.
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
#endif
    QImage img = VideoReader::firstFrame(QUrl::fromPercentEncoding(id.toUtf8()));
#ifdef _WIN32
    if (SUCCEEDED(co)) CoUninitialize();
#endif
    if (!img.isNull() && requestedSize.isValid())
        img = img.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (size) *size = img.size();
    return img;
}
