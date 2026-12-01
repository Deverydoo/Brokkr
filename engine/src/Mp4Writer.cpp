#include "Mp4Writer.h"

#include <QDir>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
using Microsoft::WRL::ComPtr;
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

struct Mp4Writer::Impl
{
#ifdef _WIN32
    ComPtr<IMFSinkWriter> writer;
    DWORD videoStream = 0, audioStream = 0;
#endif
    bool hasAudio = false;
    int fps = 24;
    int sourceRate = 48000, channels = 2;
    LONGLONG frameIndex = 0;
    LONGLONG audioFrames = 0;            // 48 kHz frames written
    std::vector<unsigned char> bgra;
};

namespace {
QString hr(const char* what, long code)
{
    return QStringLiteral("%1 failed (0x%2)").arg(QLatin1String(what)).arg(quint32(code), 8, 16, QLatin1Char('0'));
}
constexpr int kAudioRate = 48000;       // AAC accepts 44.1 or 48 kHz
}  // namespace

Mp4Writer::Mp4Writer() : d(new Impl) {}
Mp4Writer::~Mp4Writer() = default;

bool Mp4Writer::open(const QString& path, int width, int height, int fps, int audioRate, int audioChannels, QString* error)
{
#ifdef _WIN32
    width_ = width & ~1;
    height_ = height & ~1;
    d->fps = std::max(1, fps);
    d->hasAudio = audioRate > 0 && audioChannels > 0;
    d->sourceRate = audioRate;
    d->channels = std::clamp(audioChannels, 1, 2);
    if (width_ < 16 || height_ < 16) { *error = QStringLiteral("The video is too small to encode."); return false; }

    ComPtr<IMFAttributes> attrs;
    MFCreateAttributes(&attrs, 1);
    attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    HRESULT h = MFCreateSinkWriterFromURL(wpath.c_str(), nullptr, attrs.Get(), &d->writer);
    if (FAILED(h)) { *error = hr("Creating the MP4 file", h); return false; }

    // Video out: H.264. About 0.2 bits a pixel: clean for generated video.
    const UINT32 bitrate = UINT32(std::clamp(double(width_) * height_ * d->fps * 0.2, 1.0e6, 40.0e6));
    ComPtr<IMFMediaType> out;
    MFCreateMediaType(&out);
    out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    out->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
    out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
    MFSetAttributeSize(out.Get(), MF_MT_FRAME_SIZE, width_, height_);
    MFSetAttributeRatio(out.Get(), MF_MT_FRAME_RATE, d->fps, 1);
    MFSetAttributeRatio(out.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    h = d->writer->AddStream(out.Get(), &d->videoStream);
    if (FAILED(h)) { *error = hr("Setting up the H.264 encoder", h); return false; }

    // Video in: 32-bit RGB, top-down (a positive stride says so).
    ComPtr<IMFMediaType> in;
    MFCreateMediaType(&in);
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    in->SetUINT32(MF_MT_DEFAULT_STRIDE, UINT32(width_ * 4));
    MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, width_, height_);
    MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, d->fps, 1);
    MFSetAttributeRatio(in.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    h = d->writer->SetInputMediaType(d->videoStream, in.Get(), nullptr);
    if (FAILED(h)) { *error = hr("Giving the encoder RGB frames", h); return false; }

    if (d->hasAudio) {
        ComPtr<IMFMediaType> aout;
        MFCreateMediaType(&aout);
        aout->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        aout->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        aout->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        aout->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAudioRate);
        aout->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, d->channels);
        aout->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);     // 192 kbit/s
        h = d->writer->AddStream(aout.Get(), &d->audioStream);
        if (FAILED(h)) { *error = hr("Setting up the AAC encoder", h); return false; }
        ComPtr<IMFMediaType> ain;
        MFCreateMediaType(&ain);
        ain->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
        ain->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
        ain->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        ain->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, kAudioRate);
        ain->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, d->channels);
        ain->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 2 * d->channels);
        ain->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kAudioRate * 2 * d->channels);
        h = d->writer->SetInputMediaType(d->audioStream, ain.Get(), nullptr);
        if (FAILED(h)) { *error = hr("Giving the encoder sound", h); return false; }
    }

    h = d->writer->BeginWriting();
    if (FAILED(h)) { *error = hr("Starting the MP4", h); return false; }
    d->bgra.resize(size_t(width_) * height_ * 4);
    return true;
#else
    Q_UNUSED(path) Q_UNUSED(width) Q_UNUSED(height) Q_UNUSED(fps) Q_UNUSED(audioRate) Q_UNUSED(audioChannels)
    *error = QStringLiteral("MP4 writing needs Windows");
    return false;
#endif
}

bool Mp4Writer::addFrame(const unsigned char* rgb, int stride)
{
#ifdef _WIN32
    if (!d->writer) return false;
    for (int y = 0; y < height_; ++y) {
        const unsigned char* s = rgb + size_t(y) * stride;
        unsigned char* t = d->bgra.data() + size_t(y) * width_ * 4;
        for (int x = 0; x < width_; ++x, s += 3, t += 4) {
            t[0] = s[2]; t[1] = s[1]; t[2] = s[0]; t[3] = 255;
        }
    }
    ComPtr<IMFMediaBuffer> buf;
    const DWORD size = DWORD(d->bgra.size());
    if (FAILED(MFCreateMemoryBuffer(size, &buf))) return false;
    BYTE* p = nullptr;
    buf->Lock(&p, nullptr, nullptr);
    std::memcpy(p, d->bgra.data(), size);
    buf->Unlock();
    buf->SetCurrentLength(size);
    ComPtr<IMFSample> sample;
    MFCreateSample(&sample);
    sample->AddBuffer(buf.Get());
    const LONGLONG duration = 10'000'000LL / d->fps;
    sample->SetSampleTime(d->frameIndex * duration);
    sample->SetSampleDuration(duration);
    ++d->frameIndex;
    return SUCCEEDED(d->writer->WriteSample(d->videoStream, sample.Get()));
#else
    Q_UNUSED(rgb) Q_UNUSED(stride)
    return false;
#endif
}

bool Mp4Writer::addAudio(const std::vector<float>& interleaved)
{
#ifdef _WIN32
    if (!d->writer || !d->hasAudio || interleaved.empty()) return d->hasAudio ? false : true;
    const int ch = d->channels;
    const size_t inFrames = interleaved.size() / size_t(ch);
    // Linear resampling to 48 kHz (generated sound; good enough, and simple).
    const double step = double(d->sourceRate) / kAudioRate;
    const size_t outFrames = size_t(std::floor(double(inFrames) / step));
    std::vector<int16_t> pcm(outFrames * ch);
    for (size_t i = 0; i < outFrames; ++i) {
        const double pos = i * step;
        const size_t a = size_t(pos);
        const size_t b = std::min(a + 1, inFrames - 1);
        const double f = pos - double(a);
        for (int c = 0; c < ch; ++c) {
            const double v = interleaved[a * ch + c] * (1.0 - f) + interleaved[b * ch + c] * f;
            pcm[i * ch + c] = int16_t(std::lround(std::clamp(v, -1.0, 1.0) * 32767.0));
        }
    }
    const DWORD size = DWORD(pcm.size() * sizeof(int16_t));
    ComPtr<IMFMediaBuffer> buf;
    if (FAILED(MFCreateMemoryBuffer(size, &buf))) return false;
    BYTE* p = nullptr;
    buf->Lock(&p, nullptr, nullptr);
    std::memcpy(p, pcm.data(), size);
    buf->Unlock();
    buf->SetCurrentLength(size);
    ComPtr<IMFSample> sample;
    MFCreateSample(&sample);
    sample->AddBuffer(buf.Get());
    sample->SetSampleTime(d->audioFrames * 10'000'000LL / kAudioRate);
    sample->SetSampleDuration(LONGLONG(outFrames) * 10'000'000LL / kAudioRate);
    d->audioFrames += LONGLONG(outFrames);
    return SUCCEEDED(d->writer->WriteSample(d->audioStream, sample.Get()));
#else
    Q_UNUSED(interleaved)
    return false;
#endif
}

bool Mp4Writer::finish(QString* error)
{
#ifdef _WIN32
    if (!d->writer) return false;
    const HRESULT h = d->writer->Finalize();
    d->writer.Reset();
    if (FAILED(h)) { *error = hr("Finishing the MP4", h); return false; }
    return true;
#else
    Q_UNUSED(error)
    return false;
#endif
}
