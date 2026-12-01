// The app's logic without a GPU: the catalog, the form-to-engine mapping and
// the settings each picture carries. Writes only to a temporary folder.

#include "AppSettings.h"
#include "Catalog.h"
#include "Downloads.h"
#include "Gallery.h"
#include "Generator.h"

#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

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
            QVERIFY(m.value("defaults").toObject().contains("sample.steps"));
            const QJsonObject comps = m.value("components").toObject();
            QVERIFY(comps.contains("diffusion_model_path"));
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
