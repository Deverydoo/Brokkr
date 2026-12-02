#include "Generator.h"

#include "AppSettings.h"
#include "Catalog.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QUrl>

#include <cmath>

Q_LOGGING_CATEGORY(lcEngine, "brokkr.engine")

Generator::Generator(AppSettings* settings, Catalog* catalog, QObject* parent)
    : QObject(parent), settings_(settings), catalog_(catalog)
{
    idle_.setSingleShot(true);
    connect(&idle_, &QTimer::timeout, this, [this] {
        if (!busy()) {
            qCInfo(lcEngine) << "Idle: ending the engine to free the GPU";
            freeGpu();
        }
    });
}

Generator::~Generator()
{
    quitting_ = true;
    if (worker_) {
        send({{"cmd", "quit"}});
        worker_->closeWriteChannel();
        if (!worker_->waitForFinished(3000))
            worker_->kill();
    }
}

void Generator::setState(const QString& s)
{
    if (s == state_) return;
    state_ = s;
    emit stateChanged();
}

void Generator::setStatus(const QString& s)
{
    if (s == status_) return;
    status_ = s;
    emit statusChanged();
}

void Generator::setProgress(double p)
{
    if (qFuzzyCompare(p + 2.0, progress_ + 2.0)) return;
    progress_ = p;
    emit progressChanged();
}

bool Generator::ensureWorker()
{
    if (worker_ && worker_->state() != QProcess::NotRunning)
        return true;
    const QString exe = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("BrokkrWorker.exe"));
    if (!QFileInfo::exists(exe)) {
        emit message(QStringLiteral("The engine (BrokkrWorker.exe) is missing from %1.")
                         .arg(QDir::toNativeSeparators(QCoreApplication::applicationDirPath())));
        return false;
    }
    worker_ = new QProcess(this);
    worker_->setProgram(exe);
    worker_->setWorkingDirectory(QCoreApplication::applicationDirPath());
    worker_->setProcessChannelMode(QProcess::SeparateChannels);
    connect(worker_, &QProcess::readyReadStandardOutput, this, &Generator::onStdout);
    connect(worker_, &QProcess::readyReadStandardError, this, [this] {
        // Both pipes are always drained, so a chatty library can't fill one and stall the worker.
        const QByteArray err = worker_->readAllStandardError();
        for (const QByteArray& line : err.split('\n'))
            if (!line.trimmed().isEmpty()) qCDebug(lcEngine).noquote() << QString::fromUtf8(line.trimmed());
    });
    connect(worker_, &QProcess::finished, this, &Generator::onExited);
    connect(worker_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit message(QStringLiteral("The engine couldn't start: %1").arg(worker_->errorString()));
            setState(QStringLiteral("stopped"));
        }
    });
    outBuffer_.clear();
    loadedKey_.clear();
    setState(QStringLiteral("starting"));
    worker_->start();
    return true;
}

void Generator::send(const QJsonObject& cmd)
{
    if (!worker_) return;
    worker_->write(QJsonDocument(cmd).toJson(QJsonDocument::Compact) + '\n');
}

QJsonObject Generator::buildRequest(const QVariantMap& form, const QVariantMap& model, const QString& id,
                                    const QString& outputDir)
{
    const QVariantMap ui = model.value("ui").toMap();
    const bool video = model.value("kind").toString() == QLatin1String("video");
    QJsonObject params = QJsonObject::fromVariantMap(model.value("defaults").toMap());
    params.insert("prompt", form.value("prompt").toString());
    if (ui.value("negativePrompt").toBool() && !form.value("negative").toString().trimmed().isEmpty())
        params.insert("negative_prompt", form.value("negative").toString());
    for (const auto& [formKey, key] : {std::pair{"width", "width"}, {"height", "height"}, {"steps", "sample.steps"}}) {
        const int v = form.value(QLatin1String(formKey)).toInt();
        if (v > 0) params.insert(QLatin1String(key), v);
    }
    if (video) {
        // Length in seconds to frames. Video models want a frame count of the
        // form step * n + 1 (Wan: 4n + 1).
        const int fps = params.value("fps").toInt(24);
        const int step = qMax(1, ui.value("frameStep", 4).toInt());
        const double seconds = form.value("seconds").toDouble();
        if (seconds > 0) {
            const int n = qMax(1, int(std::lround(seconds * fps / step)));
            params.insert("video_frames", n * step + 1);
        }
    } else if (form.value("count").toInt() > 0) {
        params.insert("batch_count", form.value("count").toInt());
    }
    if (ui.value("guidance").toBool() && form.value("guidance").toDouble() > 0)
        params.insert("sample.guidance.txt_cfg", form.value("guidance").toDouble());
    params.insert("seed", form.contains("seed") ? form.value("seed").toLongLong() : -1);

    QJsonObject inputs;
    const QStringList refs = form.value("refs").toStringList();
    const int maxRefs = ui.value("maxRefs").toInt();
    if (maxRefs > 0 && !refs.isEmpty())
        inputs.insert("ref_images", QJsonArray::fromStringList(refs.mid(0, maxRefs)));
    const QString init = form.value("initImage").toString();
    const QStringList abilities = model.value("abilities").toStringList();
    if (!init.isEmpty() && video && abilities.contains(QLatin1String("video-start"))) {
        inputs.insert("init_image", init);           // the video starts from this picture
    } else if (!init.isEmpty() && abilities.contains(QLatin1String("img2img"))) {
        inputs.insert("init_image", init);
        params.insert("strength", form.value("strength", 0.75).toDouble());
    }

    QJsonObject meta{{"model", model.value("id").toString()},
                     {"modelName", model.value("name").toString()},
                     {"prompt", form.value("prompt").toString()},
                     {"negative", params.value("negative_prompt").toString()},
                     {"width", params.value("width").toInt()},
                     {"height", params.value("height").toInt()},
                     {"steps", params.value("sample.steps").toInt()},
                     {"guidance", params.value("sample.guidance.txt_cfg").toDouble()}};
    if (params.contains("strength")) meta.insert("strength", params.value("strength").toDouble());

    // LoRAs: the engine gets the files and strengths; the picture remembers them by name.
    QJsonArray loras, loraMeta;
    for (const QVariant& v : form.value("loras").toList()) {
        const QVariantMap l = v.toMap();
        const QString path = l.value("path").toString();
        const double strength = l.value("strength", 1.0).toDouble();
        if (path.isEmpty() || strength == 0.0) continue;
        loras.append(QJsonObject{{"path", QDir::toNativeSeparators(path)}, {"multiplier", strength}});
        loraMeta.append(QJsonObject{{"name", l.value("name").toString()}, {"strength", strength}});
    }
    if (!loraMeta.isEmpty()) meta.insert("loras", loraMeta);
    if (video) {
        meta.insert("kind", "video");
        meta.insert("frames", params.value("video_frames").toInt());
        meta.insert("fps", params.value("fps").toInt());
    }

    QJsonObject request{{"cmd", "generate"}, {"id", id}, {"kind", video ? "video" : "image"}, {"params", params},
                        {"inputs", inputs}, {"output_dir", QDir::toNativeSeparators(outputDir)}, {"meta", meta}};
    if (!loras.isEmpty()) request.insert("loras", loras);
    return request;
}

bool Generator::generate(const QVariantMap& form)
{
    if (busy()) {
        emit message(QStringLiteral("Still working on the last one."));
        return false;
    }
    const QString modelId = form.value("model").toString();
    const QJsonObject spec = catalog_->loadSpec(modelId);
    if (spec.isEmpty()) {
        emit message(QStringLiteral("Download a model first (Models page)."));
        return false;
    }
    const QVariantMap model = catalog_->model(modelId);
    const QVariantMap ui = model.value("ui").toMap();
    if (ui.value("refsRequired").toBool() && form.value("refs").toStringList().isEmpty()) {
        emit message(QStringLiteral("%1 edits pictures: add a reference image first.").arg(model.value("name").toString()));
        return false;
    }
    if (ui.value("startRequired").toBool() && form.value("initImage").toString().isEmpty()) {
        emit message(QStringLiteral("%1 starts from a picture: add one first.").arg(model.value("name").toString()));
        return false;
    }
    if (form.value("prompt").toString().trimmed().isEmpty()) {
        emit message(QStringLiteral("Describe what you want first."));
        return false;
    }
    if (!ensureWorker()) return false;

    idle_.stop();
    requestId_ = QString::number(++requestCounter_);
    requestFailed_ = false;
    setProgress(-1);
    if (spec.value("key").toString() != loadedKey_) {
        setState(QStringLiteral("loading"));
        setStatus(QStringLiteral("Loading %1").arg(model.value("name").toString()));
        send({{"cmd", "load"}, {"id", requestId_}, {"model", spec}});
    } else {
        setState(QStringLiteral("generating"));
        setStatus(QStringLiteral("Starting"));
    }
    // The worker runs commands in order: the generate waits for the load.
    send(buildRequest(form, model, requestId_, settings_->outputFolder()));
    settings_->setLastModel(modelId);
    return true;
}

QJsonObject Generator::buildUpscaleRequest(const QString& path, const QJsonObject& spec, const QVariantMap& upscaler,
                                           int scale, const QString& id, const QString& outputDir)
{
    return {{"cmd", "upscale"}, {"id", id}, {"model", spec}, {"image", QDir::toNativeSeparators(path)},
            {"scale", scale}, {"name", upscaler.value("name").toString()},
            {"output_dir", QDir::toNativeSeparators(outputDir)}};
}

bool Generator::upscale(const QString& path, const QString& upscalerId)
{
    if (busy()) {
        emit message(QStringLiteral("Still working on the last one."));
        return false;
    }
    const QJsonObject spec = catalog_->loadSpec(upscalerId);
    const QVariantMap upscaler = catalog_->model(upscalerId);
    if (spec.isEmpty() || upscaler.value("kind").toString() != QLatin1String("upscaler")) {
        emit message(QStringLiteral("Download an upscaler first (Models page)."));
        return false;
    }
    if (!QFileInfo::exists(path)) {
        emit message(QStringLiteral("That picture isn't there any more."));
        return false;
    }
    if (!ensureWorker()) return false;

    idle_.stop();
    requestId_ = QString::number(++requestCounter_);
    requestFailed_ = false;
    setProgress(-1);
    setState(QStringLiteral("generating"));
    setStatus(QStringLiteral("Upscaling"));
    send(buildUpscaleRequest(path, spec, upscaler, settings_->upscaleBy(), requestId_, settings_->outputFolder()));
    return true;
}

void Generator::cancel()
{
    if (!busy()) return;
    setStatus(QStringLiteral("Stopping"));
    send({{"cmd", "cancel"}});
}

void Generator::freeGpu()
{
    idle_.stop();
    if (!worker_) return;
    quitting_ = true;
    send({{"cmd", "quit"}});
    worker_->closeWriteChannel();
    if (!worker_->waitForFinished(5000))
        worker_->kill();
}

void Generator::onStdout()
{
    outBuffer_ += worker_->readAllStandardOutput();
    int nl;
    while ((nl = outBuffer_.indexOf('\n')) >= 0) {
        const QByteArray line = outBuffer_.left(nl).trimmed();
        outBuffer_.remove(0, nl + 1);
        if (line.isEmpty()) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (doc.isObject()) onEvent(doc.object());
        else qCWarning(lcEngine).noquote() << "Not an event:" << QString::fromUtf8(line.left(200));
    }
}

void Generator::onEvent(const QJsonObject& ev)
{
    const QString type = ev.value("type").toString();
    const QString id = ev.value("id").toString();
    if (type == QLatin1String("log")) {
        const QString level = ev.value("level").toString(), text = ev.value("text").toString();
        if (level == QLatin1String("error")) qCWarning(lcEngine).noquote() << text;
        else qCInfo(lcEngine).noquote() << text;
        return;
    }
    if (type == QLatin1String("ready")) {
        engineInfo_ = QStringLiteral("stable-diffusion.cpp %1 (%2)").arg(ev.value("sd_version").toString(),
                                                                          ev.value("sd_commit").toString());
        qCInfo(lcEngine).noquote() << "Engine ready:" << engineInfo_ << ev.value("system").toString();
        emit engineInfoChanged();
        if (state_ == QLatin1String("starting")) setState(QStringLiteral("ready"));
        return;
    }
    if (type == QLatin1String("loaded")) {
        loadedKey_ = ev.value("key").toString();
        if (!requestId_.isEmpty()) {
            setState(QStringLiteral("generating"));
            setStatus(QStringLiteral("Starting"));
        }
        return;
    }
    if (type == QLatin1String("error")) {
        // An error ends the request it names (or, without a name, whatever is running).
        const QString text = ev.value("message").toString();
        qCWarning(lcEngine).noquote() << "Error:" << text;
        if (!id.isEmpty() && id != requestId_) return;
        if (!requestFailed_) emit message(text);
        requestFailed_ = true;
        if (state_ == QLatin1String("loading")) {
            // The generate queued behind the failed load reports its own error next; that one ends it.
            loadedKey_.clear();
            setState(QStringLiteral("failing"));
            return;
        }
        if (!requestId_.isEmpty()) finishRequest();
        return;
    }
    if (type == QLatin1String("notice")) {      // a problem that doesn't end the request
        qCWarning(lcEngine).noquote() << ev.value("message").toString();
        emit message(ev.value("message").toString());
        return;
    }
    if (id != requestId_) return;     // from a request already finished
    if (type == QLatin1String("progress")) {
        const qint64 step = ev.value("step").toInteger(), steps = ev.value("steps").toInteger();
        const QString stage = ev.value("stage").toString();
        setProgress(steps > 0 ? double(step) / double(steps) : -1);
        setStatus(steps > 0 ? QStringLiteral("%1 %2 of %3").arg(stage.isEmpty() ? QStringLiteral("Step") : stage).arg(step).arg(steps)
                            : (stage.isEmpty() ? QStringLiteral("Working") : stage));
    } else if (type == QLatin1String("preview")) {
        QUrl url = QUrl::fromLocalFile(ev.value("path").toString());
        url.setQuery(QStringLiteral("n=%1").arg(++previewCount_));   // a new URL, so the image reloads
        previewUrl_ = url.toString();
        emit previewChanged();
    } else if (type == QLatin1String("image") || type == QLatin1String("video")) {
        const QString path = ev.value("path").toString();
        sessionImages_.prepend(path);
        emit sessionImagesChanged();
        emit imageSaved(path);
    } else if (type == QLatin1String("done")) {
        if (ev.value("cancelled").toBool()) emit message(QStringLiteral("Stopped."));
        finishRequest();
    }
}

void Generator::finishRequest()
{
    requestId_.clear();
    previewUrl_.clear();
    emit previewChanged();
    setProgress(0);
    setStatus(QString());
    setState(worker_ && worker_->state() != QProcess::NotRunning ? QStringLiteral("ready") : QStringLiteral("stopped"));
    if (settings_->idleUnloadMinutes() > 0)
        idle_.start(settings_->idleUnloadMinutes() * 60 * 1000);
}

void Generator::onExited(int code, QProcess::ExitStatus status)
{
    const bool expected = quitting_;
    quitting_ = false;
    loadedKey_.clear();
    if (worker_) worker_->deleteLater();
    worker_ = nullptr;
    if (!expected) {
        qCWarning(lcEngine) << "The engine stopped: exit code" << code << (status == QProcess::CrashExit ? "(crash)" : "");
        if (!requestId_.isEmpty())
            emit message(QStringLiteral("The engine stopped unexpectedly (exit code %1). Try again; if it keeps "
                                        "happening, the log (Settings) has the details.").arg(code));
    }
    if (!requestId_.isEmpty()) finishRequest();
    setState(QStringLiteral("stopped"));
}
