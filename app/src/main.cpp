// Brokkr: make images (and soon video) on your own GPU, with open models.

#include "AppSettings.h"
#include "Catalog.h"
#include "Downloads.h"
#include "Gallery.h"
#include "Generator.h"
#include "Log.h"

#include <QFile>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QtQml/qqmlextensionplugin.h>

Q_IMPORT_QML_PLUGIN(BrokkrPlugin)

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Chaos Rift Entertainment");
    app.setApplicationName("Brokkr");
    app.setApplicationVersion(BROKKR_VERSION);
    QQuickStyle::setStyle("Basic");   // the controls are styled by the theme, not by Windows
    brokkr_log::install();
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
    QObject::connect(&generator, &Generator::imageSaved, &gallery, &Gallery::rescan);

    QQmlApplicationEngine engine;
    QQmlContext* ctx = engine.rootContext();
    ctx->setContextProperty("settings", &settings);
    ctx->setContextProperty("catalog", &catalog);
    ctx->setContextProperty("generator", &generator);
    ctx->setContextProperty("gallery", &gallery);
    ctx->setContextProperty("logFolder", brokkr_log::folder());
    engine.loadFromModule("Brokkr", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    return app.exec();
}
