// Brokkr: make pictures and videos on your own GPU, with open models.

#include "AppSettings.h"
#include "Catalog.h"
#include "Downloads.h"
#include "Gallery.h"
#include "Generator.h"
#include "Log.h"
#include "Loras.h"
#include "VideoView.h"

#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QtQml/qqmlextensionplugin.h>

#ifdef _WIN32
#include <mfapi.h>
#pragma comment(lib, "mfplat.lib")
#endif

Q_IMPORT_QML_PLUGIN(BrokkrPlugin)

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Chaos Rift Entertainment");
    app.setApplicationName("Brokkr");
    app.setApplicationVersion(BROKKR_VERSION);
    QQuickStyle::setStyle("Basic");   // the controls are styled by the theme, not by Windows
    brokkr_log::install();
#ifdef _WIN32
    MFStartup(MF_VERSION, MFSTARTUP_LITE);    // plays the videos (VideoReader)
#endif
    qInfo() << "Brokkr" << BROKKR_VERSION << "starting";

    AppSettings settings;
    Downloads downloads;
    Catalog catalog(&settings, &downloads);
    {
        QFile f(":/catalog/models.json");
        QString error;
        if (!f.open(QIODevice::ReadOnly) || !catalog.load(f.readAll(), &error))
            qCritical() << "The model catalog didn't load:" << error;
    }
    Generator generator(&settings, &catalog);
    Gallery gallery(&settings);
    Loras loras(&settings);
    QObject::connect(&generator, &Generator::imageSaved, &gallery, &Gallery::rescan);

    QQmlApplicationEngine engine;
    QQmlContext* ctx = engine.rootContext();
    ctx->setContextProperty("settings", &settings);
    ctx->setContextProperty("catalog", &catalog);
    ctx->setContextProperty("generator", &generator);
    ctx->setContextProperty("gallery", &gallery);
    ctx->setContextProperty("loraLibrary", &loras);
    ctx->setContextProperty("logFolder", brokkr_log::folder());
    engine.addImageProvider("videoposter", new VideoPosterProvider);
    engine.loadFromModule("Brokkr", "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    // Developer switch: --screenshot <file.png> [page 0-3] [theme] renders the
    // window (also with QT_QPA_PLATFORM=offscreen), saves it, and exits.
    const QStringList args = app.arguments();
    const int shot = int(args.indexOf("--screenshot"));
    if (shot > 0 && shot + 1 < args.size()) {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        if (shot + 2 < args.size()) window->setProperty("page", args.at(shot + 2).toInt());
        const QString savedTheme = settings.theme();     // put back after: a screenshot changes nothing
        if (shot + 3 < args.size()) settings.setTheme(args.at(shot + 3));
        QTimer::singleShot(2500, &app, [window, &settings, savedTheme, file = args.at(shot + 1)] {
            window->grabWindow().save(file);
            settings.setTheme(savedTheme);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
