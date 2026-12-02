#pragma once

#include "stable-diffusion.h"

#include <QJsonObject>
#include <QString>

#include <atomic>

// One stable-diffusion.cpp context (load a model, generate, cancel) and one
// upscaler beside it.
// load/generate/unload run on the main thread, one at a time; cancel() may be
// called from any thread while a generation runs.
class Engine
{
public:
    Engine();
    ~Engine();

    /// Set up @p model ({key, options}). The same key as the loaded model is a
    /// no-op. False with @p error when the options are refused or the model
    /// can't make images.
    bool load(const QJsonObject& model, QString* error);
    void unload();          // the model and the upscaler
    QString loadedKey() const { return key_; }

    /// Run one `generate` command; emits progress, preview, image, done/error.
    void generate(const QJsonObject& request);
    void cancel();

    /// Run one `upscale` command: loads its upscaler if it isn't the one held,
    /// emits progress, image, done/error.
    void upscale(const QJsonObject& request);

private:
    sd_ctx_t* ctx_ = nullptr;
    QString key_;
    sd_upscaler_t* upscaler_ = nullptr;
    QString upscalerKey_;
    QString requestId_;                 // for callbacks
    QString previewPath_;
    qint64 lastPreviewMs_ = 0;
    std::atomic<bool> busy_{false};
    std::atomic<bool> cancelled_{false};

    void saveVideo(sd_result_t* result, const QString& id, const QJsonObject& params, const QJsonObject& meta,
                   const QString& outDir, qint64 seed);
    static void onProgress(const sd_generation_progress_t* p, void* self);
    static void onTileProgress(int step, int steps, float seconds, void* self);
    static void onPreview(int step, int frameCount, const sd_tensor_t* const* frames, bool noisy, void* self);
};
