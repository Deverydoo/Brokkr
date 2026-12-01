#pragma once

#include "VideoReader.h"

#include <QElapsedTimer>
#include <QQuickImageProvider>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

// Plays one of Brokkr's videos in a loop, silently, fitted inside the item
// (QML: VideoView { source: "C:/.../clip.mp4" }).
class VideoView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
    Q_PROPERTY(QString error READ error NOTIFY sourceChanged)

public:
    explicit VideoView(QQuickItem* parent = nullptr);

    QString source() const { return source_; }
    void setSource(const QString& path);
    bool playing() const { return timer_.isActive(); }
    void setPlaying(bool on);
    QString error() const { return error_; }

    void paint(QPainter* painter) override;

signals:
    void sourceChanged();
    void playingChanged();

private:
    void step();

    VideoReader reader_;
    QString source_, error_;
    QImage frame_;
    QTimer timer_;
};

// "image://videoposter/<path>": a video's first frame, for thumbnails.
class VideoPosterProvider : public QQuickImageProvider
{
public:
    VideoPosterProvider() : QQuickImageProvider(QQuickImageProvider::Image, ForceAsynchronousImageLoading) {}
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};
