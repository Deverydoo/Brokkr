#pragma once

#include <QString>

#include <memory>
#include <vector>

// Writes an MP4 with Windows' own encoders (Media Foundation): H.264 video
// and, when there is sound, AAC audio. Nothing extra to ship, and the files
// play everywhere.
//
//   Mp4Writer w;
//   w.open(path, width, height, fps, audioRate, audioChannels, &error);
//   w.addFrame(rgb, stride);   // top-down RGB, 3 bytes a pixel
//   w.addAudio(samples);       // interleaved float, -1..1 (any rate: resampled to 48 kHz)
//   w.finish(&error);
// Media Foundation must be started (MFStartup) on the calling thread's process.
class Mp4Writer
{
public:
    Mp4Writer();
    ~Mp4Writer();

    /// @p width and @p height are rounded down to even numbers (H.264 needs them).
    /// @p audioRate 0: no sound.
    bool open(const QString& path, int width, int height, int fps, int audioRate, int audioChannels, QString* error);
    bool addFrame(const unsigned char* rgb, int stride);
    bool addAudio(const std::vector<float>& interleaved);
    bool finish(QString* error);

    int width() const { return width_; }
    int height() const { return height_; }

private:
    struct Impl;
    std::unique_ptr<Impl> d;
    int width_ = 0, height_ = 0;
};
