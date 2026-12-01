#pragma once

#include <QImage>
#include <QString>

#include <memory>

// Reads an MP4's frames as images with Windows' own decoders (Media
// Foundation): for playing Brokkr's videos in the app and for the Gallery's
// thumbnails. Silent: sound plays in the system player ("Open").
// Media Foundation must be started (MFStartup) in the process.
class VideoReader
{
public:
    VideoReader();
    ~VideoReader();

    bool open(const QString& path, QString* error = nullptr);
    void close();
    bool isOpen() const;

    QImage next();          // the next frame; null at the end
    void rewind();          // back to the first frame
    double fps() const { return fps_; }
    QSize size() const { return size_; }
    qint64 durationMs() const { return durationMs_; }

    /// The first frame of @p path (a thumbnail), or a null image.
    static QImage firstFrame(const QString& path);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
    double fps_ = 24;
    QSize size_;
    qint64 durationMs_ = 0;
};
