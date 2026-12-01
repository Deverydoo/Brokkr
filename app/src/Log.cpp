#include "Log.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QStandardPaths>

namespace brokkr_log {

namespace {
QFile* logFile = nullptr;
QMutex logMutex;
QtMessageHandler previous = nullptr;

void handler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
    {
        QMutexLocker lock(&logMutex);
        if (logFile) {
            const char* level = type == QtDebugMsg ? "debug" : type == QtInfoMsg ? "info"
                              : type == QtWarningMsg ? "warn" : "error";
            const QString line = QStringLiteral("%1 %2 %3: %4\n")
                .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")),
                     QLatin1String(level), QLatin1String(ctx.category ? ctx.category : "app"), msg);
            logFile->write(line.toUtf8());
            logFile->flush();
        }
    }
    if (previous) previous(type, ctx, msg);
}
}  // namespace

QString folder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath(QStringLiteral("Brokkr/logs"));
}

void install()
{
    const QDir dir(folder());
    QDir().mkpath(dir.path());
    // brokkr.log is this run; brokkr.1.log the one before, up to .4.
    QFile::remove(dir.filePath(QStringLiteral("brokkr.4.log")));
    for (int i = 3; i >= 1; --i)
        QFile::rename(dir.filePath(QStringLiteral("brokkr.%1.log").arg(i)), dir.filePath(QStringLiteral("brokkr.%1.log").arg(i + 1)));
    QFile::rename(dir.filePath(QStringLiteral("brokkr.log")), dir.filePath(QStringLiteral("brokkr.1.log")));
    logFile = new QFile(dir.filePath(QStringLiteral("brokkr.log")));
    if (!logFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        delete logFile;
        logFile = nullptr;
    }
    previous = qInstallMessageHandler(handler);
}

}  // namespace brokkr_log
