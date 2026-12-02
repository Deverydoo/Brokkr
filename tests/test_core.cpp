// The app's logic without a GPU: the catalog, the form-to-engine mapping and
// the settings each picture carries. Writes only to a temporary folder.

#include "AppSettings.h"
#include "Catalog.h"
#include "Downloads.h"
#include "Gallery.h"
#include "Generator.h"
#include "Loras.h"
#include "Mp4Writer.h"
#include "VideoReader.h"

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <functional>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#endif

#include "test_data.h"

class TestCore : public QObject
{
    Q_OBJECT

    QTemporaryDir tmp_;

    static QByteArray shippedCatalog()
    {
        QFile f(QStringLiteral(BROKKR_CATALOG));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void initTestCase()
    {
        // Nothing touches the real settings or folders: settings go to an
        // INI file in the temporary folder.
        QVERIFY(tmp_.isValid());
        QStandardPaths::setTestModeEnabled(true);
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp_.path());
        QCoreApplication::setOrganizationName("BrokkrTests");
        QCoreApplication::setApplicationName("test_core");
    }

    // Every model's files exist in the catalog, every file has a size, a
    // checksum and an https URL, and the names stay inside their folders.
    void shippedCatalogIsComplete()
    {
        const QByteArray json = shippedCatalog();
        QVERIFY(!json.isEmpty());
        const QJsonObject root = QJsonDocument::fromJson(json).object();
        const QJsonObject files = root.value("files").toObject();
        QSet<QString> used;
        for (const QJsonValue& v : root.value("models").toArray()) {
            const QJsonObject m = v.toObject();
            QVERIFY2(!m.value("id").toString().isEmpty(), "a model without an id");
            QVERIFY(m.value("license").toObject().contains("commercial"));
            const QJsonObject comps = m.value("components").toObject();
            if (m.value("kind").toString() == "upscaler") {
                // An upscaler is one file, and says so.
                QCOMPARE(comps.keys(), QStringList{"model_path"});
                QVERIFY(m.value("abilities").toArray().contains("upscale"));
            } else {
                QVERIFY(m.value("defaults").toObject().contains("sample.steps"));
                QVERIFY(comps.contains("diffusion_model_path"));
            }
            for (const QJsonValue& fid : comps) {
                QVERIFY2(files.contains(fid.toString()), qPrintable(fid.toString()));
                used.insert(fid.toString());
            }
        }
        for (auto it = files.begin(); it != files.end(); ++it) {
            const QJsonObject f = it.value().toObject();
            QVERIFY2(f.value("url").toString().startsWith("https://"), qPrintable(it.key()));
            QVERIFY2(f.value("size").toInteger() > 0, qPrintable(it.key()));
            QCOMPARE(f.value("sha256").toString().size(), 64);
            QVERIFY2(used.contains(it.key()), qPrintable("unused file " + it.key()));
        }
        AppSettings settings;
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QString error;
        QVERIFY2(catalog.load(json, &error), qPrintable(error));
        QVERIFY(catalog.rowCount() >= 1);
    }

    void catalogRefusesNamesOutsideTheirFolder()
    {
        AppSettings settings;
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        const QByteArray bad = kBadCatalog;
        QVERIFY(!catalog.load(bad));
    }

    // A model is installed when all of its files are there at their sizes;
    // its load spec then names every file by full path.
    void installedStateAndLoadSpec()
    {
        AppSettings settings;
        settings.setModelsFolder(tmp_.filePath("models"));
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        const QByteArray json = kSmallCatalog;
        QVERIFY(catalog.load(json));
        QVERIFY(!catalog.isInstalled("m"));
        QVERIFY(catalog.loadSpec("m").isEmpty());

        QDir().mkpath(tmp_.filePath("models/diffusion_models"));
        QDir().mkpath(tmp_.filePath("models/vae"));
        auto write = [](const QString& p, const QByteArray& b) { QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(b); };
        write(tmp_.filePath("models/diffusion_models/d.gguf"), "abc");
        write(tmp_.filePath("models/vae/v.safetensors"), "x");      // wrong size: not installed
        catalog.refresh();
        QVERIFY(!catalog.isInstalled("m"));
        write(tmp_.filePath("models/vae/v.safetensors"), "xy");
        catalog.refresh();
        QVERIFY(catalog.isInstalled("m"));

        const QJsonObject spec = catalog.loadSpec("m");
        const QJsonObject opts = spec.value("options").toObject();
        QVERIFY(spec.value("key").toString().startsWith("m:"));
        QVERIFY(opts.value("diffusion_model_path").toString().endsWith("d.gguf"));
        QVERIFY(opts.value("vae_path").toString().endsWith("v.safetensors"));
        QCOMPARE(opts.value("diffusion_flash_attn").toBool(), true);
        QCOMPARE(catalog.installed().size(), 1);
    }

    // Upscalers are listed apart: the Create page's model list never offers one.
    void upscalersAreKeptApart()
    {
        AppSettings settings;
        settings.setModelsFolder(tmp_.filePath("models-up"));
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QVERIFY(catalog.load(QByteArray(kCatalogWithUpscaler)));
        QCOMPARE(catalog.upscalers().size(), 0);
        auto write = [](const QString& p, const QByteArray& b) { QFile f(p); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(b); };
        QDir().mkpath(tmp_.filePath("models-up/diffusion_models"));
        QDir().mkpath(tmp_.filePath("models-up/upscale_models"));
        write(tmp_.filePath("models-up/diffusion_models/d.gguf"), "xyz");
        write(tmp_.filePath("models-up/upscale_models/u.pth"), "xy");
        catalog.refresh();
        QCOMPARE(catalog.installed().size(), 1);
        QCOMPARE(catalog.installed().first().toMap().value("id").toString(), QString("m"));
        QCOMPARE(catalog.upscalers().size(), 1);
        QCOMPARE(catalog.upscalers().first().toMap().value("id").toString(), QString("up"));
        const QJsonObject spec = catalog.loadSpec("up");
        QVERIFY(spec.value("options").toObject().value("model_path").toString().endsWith("u.pth"));

        const QJsonObject req = Generator::buildUpscaleRequest("C:/pics/a.png", spec, catalog.model("up"), 2, "5", "C:/out");
        QCOMPARE(req.value("cmd").toString(), QString("upscale"));
        QCOMPARE(req.value("id").toString(), QString("5"));
        QCOMPARE(req.value("image").toString(), QString("C:\\pics\\a.png"));
        QCOMPARE(req.value("scale").toInt(), 2);
        QCOMPARE(req.value("name").toString(), QString("Up"));
        QCOMPARE(req.value("model").toObject(), spec);

        // Upscaling with an image model (or nothing) is refused before the worker starts.
        Generator gen(&settings, &catalog);
        QSignalSpy messages(&gen, &Generator::message);
        QVERIFY(!gen.upscale(tmp_.filePath("models-up/diffusion_models/d.gguf"), "m"));
        QVERIFY(!gen.upscale("C:/pics/a.png", ""));
        QCOMPARE(messages.size(), 2);
        QCOMPARE(gen.state(), QString("stopped"));
    }

    // LoRAs are listed from <models>/loras (subfolders too), with what each
    // file says about itself: its base model, and the words that call it up.
    void lorasReadTheirLabels()
    {
        AppSettings settings;
        settings.setModelsFolder(tmp_.filePath("models-lora"));
        const QString dir = tmp_.filePath("models-lora/loras");
        QDir().mkpath(dir + "/styles");
        // A .safetensors file: an 8-byte little-endian header length, then the JSON header.
        auto safetensors = [](const QString& path, const QJsonObject& meta) {
            const QByteArray header = QJsonDocument(QJsonObject{{"__metadata__", meta}}).toJson(QJsonDocument::Compact);
            QByteArray len(8, '\0');
            for (int i = 0; i < 8; ++i) len[i] = char((quint64(header.size()) >> (8 * i)) & 0xff);
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(len + header);
        };
        safetensors(dir + "/pixel.safetensors", {{"ss_base_model_version", "zimage"},
            {"ss_tag_frequency", "{\"1_Pixel art style.\": {\"Pixel art style.\": 1}}"}});
        safetensors(dir + "/styles/ink.safetensors", {{"modelspec.architecture", "flux-2-klein-4b/lora"},
            {"modelspec.trigger_phrase", "ink drawing"}});
        QFile junk(dir + "/notes.txt");
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("not a LoRA");
        junk.close();

        Loras loras(&settings);
        QCOMPARE(loras.items().size(), 2);
        const QVariantMap pixel = loras.find("pixel");
        QCOMPARE(pixel.value("base").toString(), QString("zimage"));
        QCOMPARE(pixel.value("trigger").toString(), QString("Pixel art style."));
        const QVariantMap ink = loras.find("styles/ink");
        QCOMPARE(ink.value("base").toString(), QString("flux-2-klein-4b"));
        QCOMPARE(ink.value("trigger").toString(), QString("ink drawing"));
        QVERIFY(ink.value("path").toString().endsWith("ink.safetensors"));
        QVERIFY(loras.find("nothing").isEmpty());

        // A file that isn't one: nothing read, nothing thrown.
        QFile bad(dir + "/bad.safetensors");
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("\xff\xff\xff\xff\xff\xff\xff\xff{}");
        bad.close();
        loras.refresh();
        QCOMPARE(loras.items().size(), 3);
        QCOMPARE(loras.find("bad").value("base").toString(), QString());
    }

    // LoRAs go to the engine by file and into the picture by name; strength 0 is left out.
    void buildRequestWithLoras()
    {
        const QVariantMap model = QJsonDocument::fromJson(kEditModel).object().toVariantMap();
        const QVariantList loras{QVariantMap{{"name", "pixel"}, {"path", "C:/m/loras/pixel.safetensors"}, {"strength", 0.8}},
                                 QVariantMap{{"name", "off"}, {"path", "C:/m/loras/off.safetensors"}, {"strength", 0.0}}};
        const QJsonObject req = Generator::buildRequest({{"prompt", "p"}, {"loras", loras}}, model, "1", "C:/out");
        const QJsonArray sent = req.value("loras").toArray();
        QCOMPARE(sent.size(), 1);
        QCOMPARE(sent.first().toObject().value("path").toString(), QString("C:\\m\\loras\\pixel.safetensors"));
        QCOMPARE(sent.first().toObject().value("multiplier").toDouble(), 0.8);
        const QJsonArray kept = req.value("meta").toObject().value("loras").toArray();
        QCOMPARE(kept.size(), 1);
        QCOMPARE(kept.first().toObject().value("name").toString(), QString("pixel"));
        QVERIFY(!Generator::buildRequest({{"prompt", "p"}}, model, "2", "C:/out").contains("loras"));
    }

    // The form becomes engine keys: the model's defaults, then what the user
    // set. Negative prompts and guidance only for models that use them;
    // reference pictures capped at the model's maximum.
    void buildRequestMapsTheForm()
    {
        const QVariantMap model = QJsonDocument::fromJson(kEditModel).object().toVariantMap();
        const QVariantMap form{{"prompt", "an old chipped butcher knife"}, {"negative", "blur"}, {"width", 1344},
                               {"height", 768}, {"steps", 12}, {"guidance", 4.0}, {"seed", 42}, {"count", 2},
                               {"refs", QStringList{"a.png", "b.png", "c.png"}}};
        const QJsonObject req = Generator::buildRequest(form, model, "7", "C:/out");
        const QJsonObject p = req.value("params").toObject();
        QCOMPARE(req.value("cmd").toString(), QString("generate"));
        QCOMPARE(req.value("id").toString(), QString("7"));
        QCOMPARE(p.value("prompt").toString(), QString("an old chipped butcher knife"));
        QVERIFY(!p.contains("negative_prompt"));                // this model has none
        QCOMPARE(p.value("sample.guidance.txt_cfg").toDouble(), 1.0);   // nor adjustable guidance
        QCOMPARE(p.value("sample.method").toString(), QString("euler"));
        QCOMPARE(p.value("width").toInt(), 1344);
        QCOMPARE(p.value("height").toInt(), 768);
        QCOMPARE(p.value("sample.steps").toInt(), 12);
        QCOMPARE(p.value("batch_count").toInt(), 2);
        QCOMPARE(p.value("seed").toInteger(), 42);
        QCOMPARE(req.value("inputs").toObject().value("ref_images").toArray().size(), 2);
        QVERIFY(!req.value("inputs").toObject().contains("init_image"));   // not an img2img model
        QCOMPARE(req.value("meta").toObject().value("modelName").toString(), QString("M"));
    }

    void buildRequestImg2ImgAndNegative()
    {
        const QVariantMap model = QJsonDocument::fromJson(kImg2ImgModel)
            .object().toVariantMap();
        const QVariantMap form{{"prompt", "p"}, {"negative", "blurry"}, {"guidance", 4.0}, {"initImage", "C:/in.png"},
                               {"strength", 0.4}, {"refs", QStringList{"x.png"}}};
        const QJsonObject req = Generator::buildRequest(form, model, "1", "C:/out");
        const QJsonObject p = req.value("params").toObject();
        QCOMPARE(p.value("negative_prompt").toString(), QString("blurry"));
        QCOMPARE(p.value("sample.guidance.txt_cfg").toDouble(), 4.0);
        QCOMPARE(p.value("seed").toInteger(), -1);              // random, picked by the engine
        QCOMPARE(p.value("strength").toDouble(), 0.4);
        QCOMPARE(req.value("inputs").toObject().value("init_image").toString(), QString("C:/in.png"));
        QVERIFY(!req.value("inputs").toObject().contains("ref_images"));   // no reference support
    }

    // Video models: the length in seconds becomes a frame count of the form
    // 4n + 1, there is no batch, and a start picture is the init image.
    void buildRequestForVideo()
    {
        const QVariantMap model = QJsonDocument::fromJson(kVideoModel).object().toVariantMap();
        const QVariantMap form{{"prompt", "sparks"}, {"seconds", 2.0}, {"count", 3}, {"initImage", "C:/start.png"},
                               {"width", 1280}, {"height", 704}};
        const QJsonObject req = Generator::buildRequest(form, model, "9", "C:/out");
        const QJsonObject p = req.value("params").toObject();
        QCOMPARE(req.value("kind").toString(), QString("video"));
        QCOMPARE(p.value("video_frames").toInt(), 49);          // 2 s at 24 fps = 48, then 4n + 1
        QCOMPARE(p.value("fps").toInt(), 24);
        QVERIFY(!p.contains("batch_count"));
        QVERIFY(!p.contains("strength"));                         // not img2img
        QCOMPARE(req.value("inputs").toObject().value("init_image").toString(), QString("C:/start.png"));
        QCOMPARE(req.value("meta").toObject().value("kind").toString(), QString("video"));
    }

    // An MP4 written by the worker's writer reads back in the app's reader:
    // the right size, frame count and orientation (top stays on top).
    void mp4RoundTrip()
    {
        MFStartup(MF_VERSION, MFSTARTUP_LITE);
        const QString path = tmp_.filePath("clip.mp4");
        Mp4Writer w;
        QString err;
        if (!w.open(path, 320, 240, 24, 0, 0, &err))
            QSKIP(qPrintable("This Windows has no Media Foundation H.264 encoder: " + err));   // some server images
        QImage frame(320, 240, QImage::Format_RGB888);
        frame.fill(Qt::blue);
        QPainter(&frame).fillRect(0, 0, 320, 120, Qt::red);     // the top half red
        for (int i = 0; i < 12; ++i)
            QVERIFY(w.addFrame(frame.constBits(), int(frame.bytesPerLine())));
        QVERIFY2(w.finish(&err), qPrintable(err));

        VideoReader r;
        QVERIFY2(r.open(path, &err), qPrintable(err));
        QCOMPARE(r.size(), QSize(320, 240));
        int frames = 0;
        QImage first;
        for (QImage f = r.next(); !f.isNull(); f = r.next()) {
            if (frames == 0) first = f;
            ++frames;
        }
        QCOMPARE(frames, 12);
        const QColor top = first.pixelColor(160, 40), bottom = first.pixelColor(160, 200);
        QVERIFY2(top.red() > 180 && top.blue() < 80, qPrintable(QString("top %1").arg(top.name())));
        QVERIFY2(bottom.blue() > 180 && bottom.red() < 80, qPrintable(QString("bottom %1").arg(bottom.name())));
        QVERIFY(!VideoReader::firstFrame(path).isNull());
    }

    // Each picture carries what made it; the Gallery reads it back.
    void galleryReadsPictureSettings()
    {
        QImage img(8, 8, QImage::Format_RGB888);
        img.fill(Qt::red);
        img.setText("brokkr", kPictureMeta);
        img.setText("parameters", "knife\nSteps: 8, Seed: 123");
        const QString path = tmp_.filePath("pic.png");
        QVERIFY(img.save(path, "PNG"));
        const QVariantMap info = Gallery::readInfo(path);
        QCOMPARE(info.value("prompt").toString(), QString("knife"));
        QCOMPARE(info.value("seed").toLongLong(), 123);
        QCOMPARE(info.value("model").toString(), QString("z-image-turbo"));
        QVERIFY(info.value("parameters").toString().contains("Steps: 8"));
    }

    // Opt-in, over the network: download a catalog model for real (sizes and
    // SHA-256 checked). BROKKR_NET_MODEL=<id>, BROKKR_NET_DIR=<models folder>.
    void downloadModelForReal()
    {
        const QString id = qEnvironmentVariable("BROKKR_NET_MODEL");
        const QString dir = qEnvironmentVariable("BROKKR_NET_DIR");
        if (id.isEmpty() || dir.isEmpty())
            QSKIP("Set BROKKR_NET_MODEL and BROKKR_NET_DIR to download a model");
        AppSettings settings;
        settings.setModelsFolder(dir);
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QVERIFY(catalog.load(shippedCatalog()));
        QSignalSpy done(&downloads, &Downloads::finished);
        QString lastFile;
        connect(&downloads, &Downloads::progress, this,
                [&](const QString&, qint64 got, qint64 total, const QString& file, int, int, bool verifying) {
                    if (file != lastFile || verifying) {
                        qInfo().noquote() << (verifying ? "checking" : "downloading") << file << got << "/" << total;
                        lastFile = verifying ? QString() : file;
                    }
                });
        catalog.download(id);
        QVERIFY(downloads.isBusy() || catalog.isInstalled(id));
        if (downloads.isBusy())
            QVERIFY(done.wait(6 * 60 * 60 * 1000));
        if (!done.isEmpty()) {
            const QList<QVariant> args = done.takeFirst();
            QVERIFY2(args.at(1).toBool(), qPrintable(args.at(3).toString()));
        }
        catalog.refresh();
        QVERIFY(catalog.isInstalled(id));
    }

    // Opt-in, on the GPU: the app's Generator drives BrokkrWorker.exe (beside
    // this test) through a picture, then a cancelled batch, then frees the GPU.
    // BROKKR_GPU_MODEL=<installed id>, BROKKR_NET_DIR=<models folder>.
    void generateForReal()
    {
        const QString id = qEnvironmentVariable("BROKKR_GPU_MODEL");
        const QString dir = qEnvironmentVariable("BROKKR_NET_DIR");
        if (id.isEmpty() || dir.isEmpty())
            QSKIP("Set BROKKR_GPU_MODEL and BROKKR_NET_DIR to generate on the GPU");
        AppSettings settings;
        settings.setModelsFolder(dir);
        settings.setOutputFolder(tmp_.filePath("out"));
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QVERIFY(catalog.load(shippedCatalog()));
        QVERIFY2(catalog.isInstalled(id), "the model isn't downloaded");
        Generator gen(&settings, &catalog);
        QSignalSpy saved(&gen, &Generator::imageSaved);
        QSignalSpy messages(&gen, &Generator::message);

        QVERIFY(gen.generate({{"model", id}, {"prompt", "an old chipped butcher knife on a wooden board"},
                              {"width", 768}, {"height", 512}, {"seed", 7}}));
        QVERIFY(gen.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!gen.busy(), 5 * 60 * 1000);
        QVERIFY2(messages.isEmpty(), qPrintable(messages.isEmpty() ? QString() : messages.first().first().toString()));
        QCOMPARE(saved.size(), 1);
        const QString path = saved.first().first().toString();
        QCOMPARE(QImage(path).size(), QSize(768, 512));
        const QVariantMap info = Gallery::readInfo(path);
        QCOMPARE(info.value("seed").toLongLong(), 7);
        QCOMPARE(info.value("model").toString(), id);
        QCOMPARE(gen.state(), QString("ready"));        // the model stays loaded

        // A batch of eight, cancelled as soon as the first steps run.
        saved.clear();
        QVERIFY(gen.generate({{"model", id}, {"prompt", "a cast iron anvil"}, {"count", 8}}));
        QTRY_VERIFY_WITH_TIMEOUT(gen.progress() > 0, 60 * 1000);
        gen.cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!gen.busy(), 60 * 1000);
        QVERIFY2(saved.size() < 8, "the cancel didn't stop the batch");

        gen.freeGpu();
        QCOMPARE(gen.state(), QString("stopped"));
    }

    // Opt-in, on the GPU: a short video through the Generator. The MP4 plays
    // back in the app's reader and its settings come back from the sidecar.
    // BROKKR_GPU_VIDEO_MODEL=<installed id>, BROKKR_NET_DIR=<models folder>.
    void generateVideoForReal()
    {
        const QString id = qEnvironmentVariable("BROKKR_GPU_VIDEO_MODEL");
        const QString dir = qEnvironmentVariable("BROKKR_NET_DIR");
        if (id.isEmpty() || dir.isEmpty())
            QSKIP("Set BROKKR_GPU_VIDEO_MODEL and BROKKR_NET_DIR to make a video on the GPU");
        MFStartup(MF_VERSION, MFSTARTUP_LITE);
        AppSettings settings;
        settings.setModelsFolder(dir);
        settings.setOutputFolder(tmp_.filePath("video"));
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QVERIFY(catalog.load(shippedCatalog()));
        QVERIFY2(catalog.isInstalled(id), "the model isn't downloaded");
        Generator gen(&settings, &catalog);
        QSignalSpy saved(&gen, &Generator::imageSaved);
        QSignalSpy messages(&gen, &Generator::message);
        QVERIFY(gen.generate({{"model", id}, {"prompt", "sparks fly from a hammer striking a glowing blade"},
                              {"width", 640}, {"height", 352}, {"steps", 12}, {"seconds", 1.0}, {"seed", 5}}));
        QTRY_VERIFY_WITH_TIMEOUT(!gen.busy(), 15 * 60 * 1000);
        QVERIFY2(messages.isEmpty(), qPrintable(messages.isEmpty() ? QString() : messages.first().first().toString()));
        QCOMPARE(saved.size(), 1);
        const QString path = saved.first().first().toString();
        QVERIFY(path.endsWith(".mp4"));
        VideoReader r;
        QVERIFY(r.open(path));
        QCOMPARE(r.size(), QSize(640, 352));
        int frames = 0;
        while (!r.next().isNull()) ++frames;
        QCOMPARE(frames, 25);                                   // 1 s at 24 fps, as 4n + 1
        const QVariantMap info = Gallery::readInfo(path);
        QCOMPARE(info.value("seed").toLongLong(), 5);
        QCOMPARE(info.value("frames").toInt(), 25);
        QCOMPARE(info.value("kind").toString(), QString("video"));
        gen.freeGpu();
    }

    // Opt-in, on the GPU: every installed catalog model through the Generator,
    // switching models inside one running worker. Each ability the model
    // claims is used: a picture from a prompt, starting from a picture
    // (img2img), editing with a reference picture, video from a prompt and
    // from a start picture. Failures are collected so one model can't hide
    // another. BROKKR_GPU_ALL=1, BROKKR_NET_DIR=<models folder>,
    // optional BROKKR_GPU_OUT=<folder to keep the results in>, optional
    // BROKKR_GPU_LORA=<name in the loras folder> (run with it on the first model it fits).
    void everyInstalledModel()
    {
        const QString dir = qEnvironmentVariable("BROKKR_NET_DIR");
        if (qEnvironmentVariable("BROKKR_GPU_ALL").isEmpty() || dir.isEmpty())
            QSKIP("Set BROKKR_GPU_ALL=1 and BROKKR_NET_DIR to run every installed model on the GPU");
        MFStartup(MF_VERSION, MFSTARTUP_LITE);
        const QString out = qEnvironmentVariable("BROKKR_GPU_OUT", tmp_.filePath("all"));
        AppSettings settings;
        settings.setModelsFolder(dir);
        settings.setOutputFolder(out);
        settings.setIdleUnloadMinutes(0);
        Downloads downloads;
        Catalog catalog(&settings, &downloads);
        QVERIFY(catalog.load(shippedCatalog()));
        Generator gen(&settings, &catalog);
        Loras loras(&settings);
        QStringList failures, done;
        QString reference;      // a picture made earlier, for the edit and start-from tests

        auto start = [&](const QString& what, const std::function<bool()>& begin, int expectFiles) -> QString {
            QSignalSpy saved(&gen, &Generator::imageSaved);
            QSignalSpy messages(&gen, &Generator::message);
            QElapsedTimer t;
            t.start();
            if (!begin()) {
                failures << what + ": didn't start (" + (messages.isEmpty() ? QString() : messages.first().first().toString()) + ")";
                return {};
            }
            if (!QTest::qWaitFor([&] { return !gen.busy(); }, 30 * 60 * 1000)) {
                gen.cancel();
                (void)QTest::qWaitFor([&] { return !gen.busy(); }, 60 * 1000);
                failures << what + ": took over 30 minutes";
                return {};
            }
            if (!messages.isEmpty()) {
                failures << what + ": " + messages.first().first().toString();
                return {};
            }
            if (saved.size() != expectFiles) {
                failures << what + QStringLiteral(": %1 files, expected %2").arg(saved.size()).arg(expectFiles);
                return {};
            }
            const QString path = saved.first().first().toString();
            qInfo().noquote() << QStringLiteral("OK %1 in %2 s: %3").arg(what).arg(t.elapsed() / 1000.0, 0, 'f', 1).arg(path);
            done << QStringLiteral("%1 (%2 s)").arg(what).arg(t.elapsed() / 1000.0, 0, 'f', 1);
            return path;
        };
        auto run = [&](const QString& what, const QVariantMap& form, int expectFiles) {
            return start(what, [&] { return gen.generate(form); }, expectFiles);
        };

        // BROKKR_GPU_ONLY=<id,id>: just those (a reference picture still comes from the first image model run).
        const QStringList only = qEnvironmentVariable("BROKKR_GPU_ONLY").split(',', Qt::SkipEmptyParts);
        for (const QVariant& v : catalog.installed()) {
            const QVariantMap m = v.toMap();
            const QString id = m.value("id").toString();
            if (!only.isEmpty() && !only.contains(id) && !reference.isEmpty()) continue;
            const QStringList abilities = m.value("abilities").toStringList();
            const QVariantMap ui = m.value("ui").toMap();
            const bool video = m.value("kind").toString() == QLatin1String("video");
            if (video) {
                // A clip plays back, and a model that makes sound gave it a soundtrack.
                auto check = [&](const QString& what, const QString& clip) {
                    if (clip.isEmpty()) return;
                    VideoReader r;
                    if (!r.open(clip) || r.next().isNull()) failures << what + ": the MP4 doesn't play back";
                    QFile side(QFileInfo(clip).path() + "/" + QFileInfo(clip).completeBaseName() + ".brokkr.json");
                    const bool sound = side.open(QIODevice::ReadOnly)
                                       && QJsonDocument::fromJson(side.readAll()).object().value("sound").toBool();
                    if (abilities.contains("sound") && !sound) failures << what + ": no soundtrack";
                };
                if (abilities.contains("video"))
                    check(id + " video", run(id + " video", {{"model", id}, {"seed", 21}, {"seconds", 2.0},
                        {"prompt", "a blacksmith hammers a glowing blade on an anvil, sparks flying, the ring of the hammer, slow push in"}}, 1));
                if (abilities.contains("video-start") && !reference.isEmpty())
                    check(id + " video from a picture", run(id + " video from a picture", {{"model", id}, {"seed", 22},
                        {"seconds", 1.0}, {"initImage", reference},
                        {"prompt", "the camera slowly circles the knife, dust drifting in the window light"}}, 1));
                if (ui.value("startRequired").toBool()) {
                    // Without its picture it says so, and nothing starts.
                    QSignalSpy said(&gen, &Generator::message);
                    if (gen.generate({{"model", id}, {"prompt", "x"}}) || said.isEmpty())
                        failures << id + ": started without the picture it needs";
                }
                continue;
            }
            QString picture;
            if (abilities.contains("text")) {
                picture = run(id + " picture", {{"model", id}, {"seed", 7},
                    {"prompt", "An old kitchen butcher knife with a chipped blade on a worn wooden board, soft window light, photograph"}}, 1);
                if (!picture.isEmpty()) {
                    const QSize want(m.value("defaults").toMap().value("width").toInt(), m.value("defaults").toMap().value("height").toInt());
                    const QSize got = QImage(picture).size();
                    if (want.isValid() && got != want)
                        failures << QStringLiteral("%1 picture: %2x%3, expected %4x%5").arg(id).arg(got.width()).arg(got.height())
                                        .arg(want.width()).arg(want.height());
                    if (reference.isEmpty()) reference = picture;
                }
            }
            const QString loraName = qEnvironmentVariable("BROKKR_GPU_LORA");
            const QVariantMap lora = loras.find(loraName);
            const QString base = lora.value("base").toString().toLower().remove(QRegularExpression("[^a-z0-9]"));
            const bool fits = !lora.isEmpty() && std::any_of(m.value("loraTags").toList().cbegin(), m.value("loraTags").toList().cend(),
                                                             [&](const QVariant& t) { return base.contains(t.toString()); });
            if (fits && !picture.isEmpty()) {
                const QString styled = run(id + " with LoRA " + loraName, {{"model", id}, {"seed", 7},
                    {"loras", QVariantList{QVariantMap{{"name", loraName}, {"path", lora.value("path")}, {"strength", 1.0}}}},
                    {"prompt", "An old kitchen butcher knife with a chipped blade on a worn wooden board, soft window light, photograph"}}, 1);
                if (!styled.isEmpty()) {
                    if (QImage(styled) == QImage(picture)) failures << id + " with LoRA: the same picture as without it";
                    const QJsonObject meta = QJsonDocument::fromJson(QImage(styled).text("brokkr").toUtf8()).object();
                    if (meta.value("loras").toArray().size() != 1) failures << id + " with LoRA: the picture doesn't name it";
                }
                // And without it again: the LoRA mustn't stay on the loaded model.
                const QString plain = run(id + " picture again", {{"model", id}, {"seed", 7},
                    {"prompt", "An old kitchen butcher knife with a chipped blade on a worn wooden board, soft window light, photograph"}}, 1);
                if (!plain.isEmpty() && QImage(plain) != QImage(picture))
                    failures << id + ": after the LoRA, the same seed gives a different picture";
            }
            if (abilities.contains("img2img") && !reference.isEmpty())
                run(id + " from a picture", {{"model", id}, {"seed", 8}, {"initImage", reference}, {"strength", 0.6},
                    {"prompt", "the same knife, rusty, on a stone kitchen counter"}}, 1);
            if (ui.value("maxRefs").toInt() > 0 && !reference.isEmpty())
                run(id + " edit", {{"model", id}, {"seed", 9}, {"refs", QStringList{reference}},
                    {"prompt", "make the knife handle bright red and add a lemon next to it"}}, 1);
        }
        // Each installed upscaler, on the first picture: twice the size, and it
        // keeps the picture's prompt and seed.
        settings.setUpscaleBy(2);
        for (const QVariant& v : catalog.upscalers()) {
            const QString id = v.toMap().value("id").toString();
            if (reference.isEmpty() || (!only.isEmpty() && !only.contains(id))) continue;
            const QString big = start(id + " upscale", [&] { return gen.upscale(reference, id); }, 1);
            if (big.isEmpty()) continue;
            const QImage before(reference), after(big);
            if (after.size() != before.size() * 2)
                failures << QStringLiteral("%1 upscale: %2x%3, expected twice %4x%5").arg(id).arg(after.width())
                                .arg(after.height()).arg(before.width()).arg(before.height());
            const QJsonObject was = QJsonDocument::fromJson(before.text("brokkr").toUtf8()).object();
            const QJsonObject now = QJsonDocument::fromJson(after.text("brokkr").toUtf8()).object();
            if (now.value("prompt") != was.value("prompt") || now.value("seed") != was.value("seed")
                || now.value("upscaled").toObject().value("scale").toInt() != 2)
                failures << id + " upscale: the picture's settings didn't carry over";
            if (!after.text("parameters").contains('\n'))
                failures << id + " upscale: the parameters text lost its line break";
        }
        gen.freeGpu();
        qInfo().noquote() << "Passed:" << done.join(", ");
        QVERIFY2(!done.isEmpty(), "no installed models to run");
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join("\n")));
    }

    void hfTokenIsNotStoredInPlainText()
    {
        AppSettings settings;
        settings.setHfToken("hf_secret_value_123");
        QVERIFY(settings.hasHfToken());
        QCOMPARE(settings.hfToken(), QString("hf_secret_value_123"));
        QVERIFY(!QSettings().value("hfToken").toByteArray().contains("hf_secret"));
        settings.setHfToken("");
        QVERIFY(!settings.hasHfToken());
    }
};

QTEST_MAIN(TestCore)
#include "test_core.moc"
