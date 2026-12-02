#include "Engine.h"
#include "Mp4Writer.h"
#include "Protocol.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <cmath>
#include <vector>

namespace {

QString lastError()
{
    const char* e = sd_get_last_error();
    return (e && *e) ? QString::fromUtf8(e) : QStringLiteral("unknown error");
}

// One option from JSON. Whole numbers are tried as integers, then floats, so
// the app needn't know each key's type; arrays of numbers are float lists.
sd_status_t setValue(sd_opt_t* opt, const QByteArray& key, const QJsonValue& v)
{
    const char* k = key.constData();
    if (v.isBool())
        return sd_opt_set_bool(opt, k, v.toBool());
    if (v.isDouble()) {
        const double d = v.toDouble();
        if (std::floor(d) == d && std::fabs(d) < 9.0e15) {
            const sd_status_t s = sd_opt_set_int(opt, k, qint64(d));
            if (s != SD_STATUS_TYPE_MISMATCH)
                return s;
        }
        return sd_opt_set_float(opt, k, d);
    }
    if (v.isString())
        return sd_opt_set_string(opt, k, v.toString().toUtf8().constData());
    if (v.isArray()) {
        std::vector<float> values;
        for (const QJsonValue& x : v.toArray())
            values.push_back(float(x.toDouble()));
        return sd_opt_set_floats(opt, k, values.data(), values.size());
    }
    return SD_STATUS_TYPE_MISMATCH;
}

bool setAll(sd_opt_t* opt, const QJsonObject& values, const QStringList& skip, QString* error)
{
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (skip.contains(it.key()))
            continue;
        if (setValue(opt, it.key().toUtf8(), it.value()) != SD_STATUS_OK) {
            *error = QStringLiteral("%1: %2").arg(it.key(), lastError());
            return false;
        }
    }
    return true;
}

// U8 [C,W,H], channels interleaved, rows packed.
sd_tensor_t* imageTensor(QImage img, QString* error)
{
    img = img.convertToFormat(QImage::Format_RGB888);
    const int w = img.width(), h = img.height();
    QByteArray pixels(qsizetype(w) * h * 3, Qt::Uninitialized);
    for (int y = 0; y < h; ++y)
        memcpy(pixels.data() + qsizetype(y) * w * 3, img.constScanLine(y), size_t(w) * 3);
    const int64_t shape[3] = {3, w, h};
    sd_tensor_t* t = sd_tensor_create(SD_TENSOR_U8, 3, shape, pixels.constData(), size_t(pixels.size()));
    if (!t)
        *error = lastError();
    return t;
}

sd_tensor_t* imageTensor(const QString& path, QString* error)
{
    const QImage img(path);
    if (img.isNull()) {
        *error = QStringLiteral("Could not read the image %1").arg(QDir::toNativeSeparators(path));
        return nullptr;
    }
    return imageTensor(img, error);
}

QImage tensorImage(const sd_tensor_t* t)
{
    if (!t || sd_tensor_type(t) != SD_TENSOR_U8 || sd_tensor_rank(t) < 3)
        return {};
    const int c = int(sd_tensor_dim(t, 0)), w = int(sd_tensor_dim(t, 1)), h = int(sd_tensor_dim(t, 2));
    const auto* data = static_cast<const uchar*>(sd_tensor_data(t));
    QImage::Format f = c == 4 ? QImage::Format_RGBA8888 : c == 1 ? QImage::Format_Grayscale8 : QImage::Format_RGB888;
    if (c != 1 && c != 3 && c != 4)
        return {};
    return QImage(data, w, h, w * c, f).copy();
}

// The "parameters" text other tools read (A1111 infotext).
QString infotext(const QJsonObject& params, qint64 seed, const QJsonObject& meta)
{
    QString s = params.value("prompt").toString();
    for (const QJsonValue& v : meta.value("loras").toArray())     // the way other tools write LoRAs
        s += QStringLiteral(" <lora:%1:%2>").arg(v.toObject().value("name").toString()).arg(v.toObject().value("strength").toDouble());
    const QString neg = params.value("negative_prompt").toString();
    if (!neg.isEmpty())
        s += QStringLiteral("\nNegative prompt: ") + neg;
    QStringList parts;
    if (params.contains("sample.steps"))
        parts << QStringLiteral("Steps: %1").arg(params.value("sample.steps").toInt());
    parts << QStringLiteral("Sampler: %1").arg(params.value("sample.method").toString(QStringLiteral("auto")));
    if (params.contains("sample.guidance.txt_cfg"))
        parts << QStringLiteral("CFG scale: %1").arg(params.value("sample.guidance.txt_cfg").toDouble());
    parts << QStringLiteral("Seed: %1").arg(seed);
    parts << QStringLiteral("Size: %1x%2").arg(params.value("width").toInt()).arg(params.value("height").toInt());
    if (meta.contains("modelName"))
        parts << QStringLiteral("Model: %1").arg(meta.value("modelName").toString());
    return s + QLatin1Char('\n') + parts.join(QStringLiteral(", "));
}

QString uniquePath(const QString& dir, const QString& base, const QString& ext = QStringLiteral("png"))
{
    QString path = QDir(dir).filePath(base + QLatin1Char('.') + ext);
    for (int n = 2; QFileInfo::exists(path); ++n)
        path = QDir(dir).filePath(QStringLiteral("%1-%2.%3").arg(base).arg(n).arg(ext));
    return path;
}

// The program stable-diffusion.cpp ran names model files by full path
// ("C:\\Users\\<name>\\..."): only the file names go into what may be shared.
QString stripPaths(QString dgl)
{
    static const QRegularExpression pathRe(QStringLiteral(R"re("(?:[A-Za-z]:|\\\\)[^"]*[\\/]([^"\\/]+)")re"));
    return dgl.replace(pathRe, QStringLiteral("\"\\1\""));
}

}  // namespace

Engine::Engine()
{
    previewPath_ = QDir(QDir::tempPath()).filePath(
        QStringLiteral("brokkr-preview-%1.jpg").arg(QCoreApplication::applicationPid()));
}

Engine::~Engine()
{
    unload();
    QFile::remove(previewPath_);
}

bool Engine::load(const QJsonObject& model, QString* error)
{
    const QString key = model.value("key").toString();
    if (ctx_ && key == key_)
        return true;
    unload();

    sd_ctx_opt_t* opt = sd_ctx_opt_create();
    if (!opt) {
        *error = QStringLiteral("out of memory");
        return false;
    }
    const QJsonObject options = model.value("options").toObject();
    bool ok = setAll(opt, options, {}, error);
    if (ok && !options.contains("n_threads"))
        sd_opt_set_int(opt, "n_threads", sd_get_num_physical_cores());
    sd_ctx_t* ctx = nullptr;
    if (ok && sd_ctx_create(opt, &ctx) != SD_STATUS_OK) {
        *error = lastError();
        ok = false;
    }
    sd_opt_free(opt);
    if (!ok)
        return false;

    // Creation is lazy: this probe is where a missing or wrong file shows.
    if (!sd_ctx_supports_image_generation(ctx) && !sd_ctx_supports_video_generation(ctx)) {
        *error = QStringLiteral("stable-diffusion.cpp doesn't recognise this model: %1").arg(lastError());
        sd_ctx_free(ctx);
        return false;
    }
    ctx_ = ctx;
    key_ = key;
    sd_set_generation_progress_callback(ctx_, &Engine::onProgress, this);
    return true;
}

void Engine::unload()
{
    if (upscaler_) {
        sd_upscaler_free(upscaler_);
        upscaler_ = nullptr;
        upscalerKey_.clear();
    }
    if (!ctx_)
        return;
    sd_set_generation_progress_callback(ctx_, nullptr, nullptr);
    sd_ctx_free(ctx_);
    ctx_ = nullptr;
    key_.clear();
}

void Engine::cancel()
{
    cancelled_ = true;
    if (ctx_ && busy_)
        sd_cancel_generation(ctx_, SD_CANCEL_ALL);
}

void Engine::generate(const QJsonObject& request)
{
    const QString id = request.value("id").toString();
    if (!ctx_) {
        protocol::error(id, QStringLiteral("No model is loaded."));
        return;
    }
    const QJsonObject params = request.value("params").toObject();
    const QJsonObject inputs = request.value("inputs").toObject();
    const QJsonObject meta = request.value("meta").toObject();
    const QString outDir = request.value("output_dir").toString();
    if (outDir.isEmpty() || !QDir().mkpath(outDir)) {
        protocol::error(id, QStringLiteral("Can't write to the output folder %1").arg(QDir::toNativeSeparators(outDir)));
        return;
    }

    // A seed below 0 means "pick one": picked here, so it can be reported and reused.
    qint64 seed = params.value("seed").toInteger(-1);
    if (seed < 0)
        seed = QRandomGenerator::global()->bounded(1, 2147483647);

    const bool isVideo = request.value("kind").toString() == QLatin1String("video");
    QString err;
    sd_opt_t* opt = isVideo ? sd_vid_gen_opt_create() : sd_img_gen_opt_create();
    std::vector<sd_tensor_t*> tensors;
    auto cleanup = [&] {
        for (sd_tensor_t* t : tensors) sd_tensor_free(t);
        sd_opt_free(opt);
    };
    bool ok = opt && setAll(opt, params, {QStringLiteral("seed")}, &err);
    if (ok && sd_opt_set_int(opt, "seed", seed) != SD_STATUS_OK) {
        err = QStringLiteral("seed: %1").arg(lastError());
        ok = false;
    }
    const std::vector<const char*> imageKeys = isVideo ? std::vector<const char*>{"init_image", "end_image"}
                                                       : std::vector<const char*>{"init_image", "mask_image", "control_image"};
    for (const char* key : imageKeys) {
        const QString path = inputs.value(QLatin1String(key)).toString();
        if (!ok || path.isEmpty())
            continue;
        sd_tensor_t* t = imageTensor(path, &err);
        ok = t && sd_opt_set_tensor(opt, key, t) == SD_STATUS_OK;
        if (t) tensors.push_back(t);
        if (!ok && err.isEmpty()) err = QStringLiteral("%1: %2").arg(QLatin1String(key), lastError());
    }
    if (ok && !isVideo && inputs.value("ref_images").isArray()) {
        std::vector<const sd_tensor_t*> refs;
        for (const QJsonValue& p : inputs.value("ref_images").toArray()) {
            sd_tensor_t* t = imageTensor(p.toString(), &err);
            if (!t) { ok = false; break; }
            tensors.push_back(t);
            refs.push_back(t);
        }
        if (ok && !refs.empty() && sd_opt_set_tensors(opt, "ref_images", refs.data(), refs.size()) != SD_STATUS_OK) {
            err = QStringLiteral("ref_images: %1").arg(lastError());
            ok = false;
        }
    }
    if (ok && request.value("loras").isArray()) {
        // The setter copies the paths, so these only need to live until it returns.
        std::vector<QByteArray> paths;
        std::vector<sd_lora_t> loras;
        for (const QJsonValue& v : request.value("loras").toArray()) {
            const QJsonObject l = v.toObject();
            paths.push_back(l.value("path").toString().toUtf8());
            loras.push_back({l.value("high_noise").toBool(), float(l.value("multiplier").toDouble(1.0)), nullptr});
        }
        for (size_t i = 0; i < loras.size(); ++i) loras[i].path = paths[i].constData();
        if (!loras.empty() && sd_opt_set_loras(opt, "loras", loras.data(), loras.size()) != SD_STATUS_OK) {
            err = QStringLiteral("LoRAs: %1").arg(lastError());
            ok = false;
        }
    }
    if (!ok) {
        cleanup();
        protocol::error(id, err.isEmpty() ? QStringLiteral("out of memory") : err);
        return;
    }

    requestId_ = id;
    lastPreviewMs_ = 0;
    cancelled_ = false;
    sd_cancel_generation(ctx_, SD_CANCEL_RESET);
    sd_set_preview_callback(&Engine::onPreview, "proj", 1, true, false, this);
    sd_result_t* result = nullptr;
    busy_ = true;
    const sd_status_t status = isVideo ? sd_generate_video(ctx_, opt, &result) : sd_generate_image(ctx_, opt, &result);
    busy_ = false;
    sd_set_preview_callback(nullptr, "none", 1, false, false, nullptr);
    const QString genError = status == SD_STATUS_OK ? QString() : lastError();
    cleanup();

    const bool cancelled = cancelled_ || status == SD_STATUS_CANCELLED;
    if (status != SD_STATUS_OK && !cancelled) {
        sd_result_free(result);
        protocol::error(id, genError);
        return;
    }

    if (isVideo) {
        if (!cancelled && result)
            saveVideo(result, id, params, meta, outDir, seed);
        sd_result_free(result);
        protocol::send({{"type", "done"}, {"id", id}, {"cancelled", cancelled}});
        return;
    }

    // Save what came back (a cancelled batch can still hold finished images).
    const size_t count = result ? sd_result_get_image_count(result) : 0;
    static const QRegularExpression seedRe(QStringLiteral(R"(\bseed\s*[=:]\s*(\d+))"));
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    for (size_t i = 0; i < count; ++i) {
        QImage img = tensorImage(sd_result_get_image(result, i));
        if (img.isNull())
            continue;
        const char* infoC = sd_result_get_generation_info(result, i);
        const QString dgl = infoC ? stripPaths(QString::fromUtf8(infoC)) : QString();
        qint64 imageSeed = seed + qint64(i);
        const auto m = seedRe.match(dgl);
        if (m.hasMatch())
            imageSeed = m.captured(1).toLongLong();

        QJsonObject imageMeta = meta;
        imageMeta.insert("seed", imageSeed);
        img.setText(QStringLiteral("parameters"), infotext(params, imageSeed, meta));
        img.setText(QStringLiteral("brokkr"), QString::fromUtf8(QJsonDocument(imageMeta).toJson(QJsonDocument::Compact)));
        if (!dgl.isEmpty())
            img.setText(QStringLiteral("dgl"), dgl);

        const QString path = uniquePath(outDir, QStringLiteral("%1-%2").arg(stamp).arg(imageSeed));
        if (!img.save(path, "PNG")) {
            protocol::send({{"type", "notice"}, {"id", id},
                            {"message", QStringLiteral("Could not save %1").arg(QDir::toNativeSeparators(path))}});
            continue;
        }
        protocol::send({{"type", "image"}, {"id", id}, {"path", path}, {"index", int(i)}, {"seed", imageSeed}});
    }
    sd_result_free(result);
    protocol::send({{"type", "done"}, {"id", id}, {"cancelled", cancelled}});
}

void Engine::upscale(const QJsonObject& request)
{
    const QString id = request.value("id").toString();
    const QJsonObject model = request.value("model").toObject();
    const QString key = model.value("key").toString();
    const QString source = request.value("image").toString();
    const QString outDir = request.value("output_dir").toString();
    if (outDir.isEmpty() || !QDir().mkpath(outDir)) {
        protocol::error(id, QStringLiteral("Can't write to the output folder %1").arg(QDir::toNativeSeparators(outDir)));
        return;
    }

    // The upscaler stays loaded for the next picture; another one replaces it.
    if (!upscaler_ || key != upscalerKey_) {
        if (upscaler_) {
            sd_upscaler_free(upscaler_);
            upscaler_ = nullptr;
            upscalerKey_.clear();
        }
        protocol::send({{"type", "progress"}, {"id", id}, {"stage", "Loading the upscaler"}, {"step", 0}, {"steps", 0}});
        sd_upscaler_opt_t* opt = sd_upscaler_opt_create();
        QString err;
        const QJsonObject options = model.value("options").toObject();
        bool ok = opt && setAll(opt, options, {}, &err);
        if (ok && !options.contains("n_threads"))
            sd_opt_set_int(opt, "n_threads", sd_get_num_physical_cores());
        if (ok && sd_upscaler_create(opt, &upscaler_) != SD_STATUS_OK) {
            err = lastError();
            ok = false;
        }
        sd_opt_free(opt);
        if (ok && sd_upscaler_get_scale(upscaler_) < 2) {
            err = QStringLiteral("stable-diffusion.cpp doesn't recognise this upscaler: %1").arg(lastError());
            ok = false;
        }
        if (!ok) {
            if (upscaler_) sd_upscaler_free(upscaler_);
            upscaler_ = nullptr;
            protocol::error(id, err.isEmpty() ? QStringLiteral("out of memory") : err);
            return;
        }
        upscalerKey_ = key;
    }
    const int modelScale = sd_upscaler_get_scale(upscaler_);
    // A smaller scale than the model's: upscale fully, then shrink (sharper than upscaling less).
    const int scale = qBound(1, request.value("scale").toInt(modelScale), modelScale);

    // QImage, not QImageReader: the reader's text() collapses whitespace (the
    // newline between the prompt and the settings).
    const QImage sourceImage(source);
    if (sourceImage.isNull()) {
        protocol::error(id, QStringLiteral("Could not read the image %1").arg(QDir::toNativeSeparators(source)));
        return;
    }
    QString err;
    sd_tensor_t* image = imageTensor(sourceImage, &err);
    if (!image) {
        protocol::error(id, err);
        return;
    }
    protocol::send({{"type", "progress"}, {"id", id}, {"stage", "Upscaling"}, {"step", 0}, {"steps", 0}});
    sd_upscale_opt_t* opt = sd_upscale_opt_create();
    sd_result_t* result = nullptr;
    sd_status_t status = opt ? sd_opt_set_tensor(opt, "image", image) : SD_STATUS_OUT_OF_MEMORY;
    requestId_ = id;
    lastPreviewMs_ = 0;
    cancelled_ = false;     // the upscaler can't be interrupted: a cancel throws its result away
    sd_set_progress_callback(&Engine::onTileProgress, this);     // the upscaler counts its tiles here
    if (status == SD_STATUS_OK)
        status = sd_upscale(upscaler_, opt, &result);
    sd_set_progress_callback(nullptr, nullptr);
    const QString upError = status == SD_STATUS_OK ? QString() : lastError();
    sd_opt_free(opt);
    sd_tensor_free(image);
    QImage img = status == SD_STATUS_OK && result && sd_result_get_image_count(result) > 0
                     ? tensorImage(sd_result_get_image(result, 0)) : QImage();
    sd_result_free(result);
    if (cancelled_) {
        protocol::send({{"type", "done"}, {"id", id}, {"cancelled", true}});
        return;
    }
    if (img.isNull()) {
        protocol::error(id, upError.isEmpty() ? QStringLiteral("The upscaler returned nothing.") : upError);
        return;
    }

    if (scale < modelScale)
        img = img.scaled(sourceImage.size() * scale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);

    // What made the source goes along, plus what was done to it.
    const QString name = request.value("name").toString();
    QJsonObject meta = QJsonDocument::fromJson(sourceImage.text(QStringLiteral("brokkr")).toUtf8()).object();
    const int before = meta.value("upscaled").toObject().value("scale").toInt(1);
    meta.insert("upscaled", QJsonObject{{"by", name}, {"scale", before * scale},
                                        {"width", img.width()}, {"height", img.height()}});
    img.setText(QStringLiteral("brokkr"), QString::fromUtf8(QJsonDocument(meta).toJson(QJsonDocument::Compact)));
    QString parameters = sourceImage.text(QStringLiteral("parameters"));
    if (!parameters.isEmpty()) {
        parameters += QStringLiteral(", Postprocess upscale by: %1, Postprocess upscaler: %2").arg(scale).arg(name);
        img.setText(QStringLiteral("parameters"), parameters);
    }
    const QString dgl = sourceImage.text(QStringLiteral("dgl"));
    if (!dgl.isEmpty())
        img.setText(QStringLiteral("dgl"), dgl);

    const QString path = uniquePath(outDir, QStringLiteral("%1-x%2").arg(QFileInfo(source).completeBaseName()).arg(scale));
    protocol::send({{"type", "progress"}, {"id", id}, {"stage", "Saving"}, {"step", 0}, {"steps", 0}});
    // Lighter compression than Qt's default: a 16-megapixel PNG then saves in
    // about a second instead of five, for a slightly bigger file.
    if (!img.save(path, "PNG", 70)) {
        protocol::error(id, QStringLiteral("Could not save %1").arg(QDir::toNativeSeparators(path)));
        return;
    }
    protocol::send({{"type", "image"}, {"id", id}, {"path", path}, {"index", 0}, {"seed", meta.value("seed").toInteger()}});
    protocol::send({{"type", "done"}, {"id", id}, {"cancelled", false}});
}

void Engine::saveVideo(sd_result_t* result, const QString& id, const QJsonObject& params, const QJsonObject& meta,
                       const QString& outDir, qint64 seed)
{
    const size_t frames = sd_result_get_image_count(result);
    if (frames == 0) {
        protocol::error(id, QStringLiteral("The model returned no frames."));
        return;
    }
    int fps = sd_result_get_fps(result);
    if (fps <= 0) fps = params.value("fps").toInt(16);
    const QImage first = tensorImage(sd_result_get_image(result, 0));
    if (first.isNull()) {
        protocol::error(id, QStringLiteral("The model returned frames Brokkr can't read."));
        return;
    }

    // Sound, when the model makes it (F32 [channels, samples], interleaved).
    std::vector<float> audio;
    int audioRate = 0, channels = 0;
    if (const sd_audio_t* a = sd_result_get_audio(result); a && a->data && sd_tensor_rank(a->data) == 2
        && sd_tensor_type(a->data) == SD_TENSOR_F32 && a->sample_rate > 0) {
        channels = int(sd_tensor_dim(a->data, 0));
        const size_t n = size_t(sd_tensor_dim(a->data, 1));
        const float* data = static_cast<const float*>(sd_tensor_data(a->data));
        if (channels == 1 || channels == 2) {
            audio.assign(data, data + n * size_t(channels));
            audioRate = int(a->sample_rate);
        } else {
            channels = 0;
        }
    }

    const char* infoC = sd_result_get_generation_info(result, 0);
    const QString dgl = infoC ? stripPaths(QString::fromUtf8(infoC)) : QString();
    static const QRegularExpression seedRe(QStringLiteral(R"(\bseed\s*[=:]\s*(\d+))"));
    if (const auto m = seedRe.match(dgl); m.hasMatch())
        seed = m.captured(1).toLongLong();

    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    const QString path = uniquePath(outDir, QStringLiteral("%1-%2").arg(stamp).arg(seed), QStringLiteral("mp4"));
    protocol::send({{"type", "progress"}, {"id", id}, {"stage", "encoding"}, {"step", 0}, {"steps", qint64(frames)}});
    Mp4Writer writer;
    QString err;
    if (!writer.open(path, first.width(), first.height(), fps, audioRate, channels, &err)) {
        protocol::error(id, err);
        return;
    }
    for (size_t i = 0; i < frames; ++i) {
        QImage img = tensorImage(sd_result_get_image(result, i));
        if (img.size() != first.size()) img = img.scaled(first.size());
        img = img.convertToFormat(QImage::Format_RGB888);
        if (!writer.addFrame(img.constBits(), int(img.bytesPerLine()))) {
            writer.finish(&err);
            QFile::remove(path);
            protocol::error(id, QStringLiteral("Encoding frame %1 failed.").arg(i + 1));
            return;
        }
        if (i % 8 == 7)
            protocol::send({{"type", "progress"}, {"id", id}, {"stage", "encoding"}, {"step", qint64(i + 1)}, {"steps", qint64(frames)}});
    }
    if (!audio.empty() && !writer.addAudio(audio))
        protocol::send({{"type", "notice"}, {"id", id}, {"message", QStringLiteral("The sound couldn't be added to the video.")}});
    if (!writer.finish(&err)) {
        QFile::remove(path);
        protocol::error(id, err);
        return;
    }

    // What made it, beside the video (MP4 has no handy place for it).
    QJsonObject sidecar = meta;
    sidecar.insert("seed", seed);
    sidecar.insert("kind", "video");
    sidecar.insert("frames", qint64(frames));
    sidecar.insert("fps", fps);
    sidecar.insert("sound", !audio.empty());
    sidecar.insert("parameters", infotext(params, seed, meta));
    if (!dgl.isEmpty()) sidecar.insert("dgl", dgl);
    QFile side(QFileInfo(path).path() + QLatin1Char('/') + QFileInfo(path).completeBaseName() + QStringLiteral(".brokkr.json"));
    if (side.open(QIODevice::WriteOnly))
        side.write(QJsonDocument(sidecar).toJson());

    protocol::send({{"type", "video"}, {"id", id}, {"path", path}, {"seed", seed}, {"frames", qint64(frames)},
                    {"fps", fps}, {"sound", !audio.empty()}});
}

void Engine::onProgress(const sd_generation_progress_t* p, void* self)
{
    auto* e = static_cast<Engine*>(self);
    protocol::send({{"type", "progress"},
                    {"id", e->requestId_},
                    {"stage", QString::fromUtf8(p->stage ? p->stage : "")},
                    {"step", qint64(p->completed)},
                    {"steps", qint64(p->total)}});
}

void Engine::onTileProgress(int step, int steps, float, void* self)
{
    auto* e = static_cast<Engine*>(self);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (step < steps && now - e->lastPreviewMs_ < 100)     // at most ten a second
        return;
    e->lastPreviewMs_ = now;
    protocol::send({{"type", "progress"}, {"id", e->requestId_}, {"stage", "Upscaling"}, {"step", step}, {"steps", steps}});
}

void Engine::onPreview(int step, int frameCount, const sd_tensor_t* const* frames, bool, void* self)
{
    auto* e = static_cast<Engine*>(self);
    if (frameCount < 1 || !frames || !frames[0])
        return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - e->lastPreviewMs_ < 250)       // at most four a second
        return;
    e->lastPreviewMs_ = now;
    const QImage img = tensorImage(frames[0]);
    if (img.isNull())
        return;
    // Written beside, then swapped in, so the app never reads half a file.
    // JPEG is quick to write; it needs Qt's jpeg plugin, so PNG stands in without it.
    const QString tmp = e->previewPath_ + QStringLiteral(".tmp");
    if (!img.save(tmp, "JPG", 85) && !img.save(tmp, "PNG", 90))
        return;
    QFile::remove(e->previewPath_);
    if (!QFile::rename(tmp, e->previewPath_))
        return;
    protocol::send({{"type", "preview"}, {"id", e->requestId_}, {"path", e->previewPath_}, {"step", step}});
}
