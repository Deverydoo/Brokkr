#include "VideoReader.h"

#include <QDir>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <propvarutil.h>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "propsys.lib")
using Microsoft::WRL::ComPtr;
#endif

#include <cstring>

struct VideoReader::Impl
{
#ifdef _WIN32
    ComPtr<IMFSourceReader> reader;
#endif
    LONG stride = 0;
};

VideoReader::VideoReader() : d(new Impl) {}
VideoReader::~VideoReader() = default;

bool VideoReader::isOpen() const
{
#ifdef _WIN32
    return d->reader != nullptr;
#else
    return false;
#endif
}

void VideoReader::close()
{
#ifdef _WIN32
    d->reader.Reset();
#endif
}

bool VideoReader::open(const QString& path, QString* error)
{
    close();
#ifdef _WIN32
    auto fail = [error](const QString& why) { if (error) *error = why; return false; };
    ComPtr<IMFAttributes> attrs;
    MFCreateAttributes(&attrs, 1);
    // Let Media Foundation convert to RGB32 (and scale the colour range) for us.
    attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
    const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
    if (FAILED(MFCreateSourceReaderFromURL(wpath.c_str(), attrs.Get(), &d->reader)))
        return fail(QStringLiteral("Can't open %1").arg(QDir::toNativeSeparators(path)));
    d->reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    d->reader->SetStreamSelection(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);
    ComPtr<IMFMediaType> want;
    MFCreateMediaType(&want);
    want->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    want->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
    if (FAILED(d->reader->SetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, want.Get()))) {
        close();
        return fail(QStringLiteral("Can't decode %1").arg(QDir::toNativeSeparators(path)));
    }
    ComPtr<IMFMediaType> got;
    d->reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &got);
    UINT32 w = 0, h = 0, num = 0, den = 0;
    MFGetAttributeSize(got.Get(), MF_MT_FRAME_SIZE, &w, &h);
    size_ = QSize(int(w), int(h));
    if (SUCCEEDED(MFGetAttributeRatio(got.Get(), MF_MT_FRAME_RATE, &num, &den)) && den > 0 && num > 0)
        fps_ = double(num) / den;
    UINT32 stride = 0;
    d->stride = SUCCEEDED(got->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)) ? LONG(INT32(stride)) : LONG(w * 4);
    PROPVARIANT var;
    PropVariantInit(&var);
    if (SUCCEEDED(d->reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &var))) {
        ULONGLONG dur = 0;
        PropVariantToUInt64(var, &dur);
        durationMs_ = qint64(dur / 10000);
    }
    PropVariantClear(&var);
    return size_.isValid();
#else
    Q_UNUSED(path)
    if (error) *error = QStringLiteral("Video needs Windows");
    return false;
#endif
}

QImage VideoReader::next()
{
#ifdef _WIN32
    if (!d->reader) return {};
    for (;;) {
        DWORD flags = 0;
        ComPtr<IMFSample> sample;
        if (FAILED(d->reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, nullptr, &flags, nullptr, &sample)))
            return {};
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) return {};
        if (!sample) continue;      // a gap; read on
        ComPtr<IMFMediaBuffer> buf;
        if (FAILED(sample->ConvertToContiguousBuffer(&buf))) return {};
        BYTE* data = nullptr;
        DWORD len = 0;
        if (FAILED(buf->Lock(&data, nullptr, &len))) return {};
        const int w = size_.width(), h = size_.height();
        const LONG pitch = d->stride < 0 ? -d->stride : d->stride;
        QImage img(w, h, QImage::Format_RGB32);
        if (DWORD(pitch) * DWORD(h) <= len) {
            for (int y = 0; y < h; ++y) {
                // A negative stride means the rows are stored bottom-up.
                const int row = d->stride < 0 ? h - 1 - y : y;
                std::memcpy(img.scanLine(y), data + size_t(row) * pitch, size_t(w) * 4);
            }
        } else {
            img = QImage();
        }
        buf->Unlock();
        return img;
    }
#else
    return {};
#endif
}

void VideoReader::rewind()
{
#ifdef _WIN32
    if (!d->reader) return;
    PROPVARIANT pos;
    InitPropVariantFromInt64(0, &pos);
    d->reader->SetCurrentPosition(GUID_NULL, pos);
    PropVariantClear(&pos);
#endif
}

QImage VideoReader::firstFrame(const QString& path)
{
    VideoReader r;
    return r.open(path) ? r.next() : QImage();
}
