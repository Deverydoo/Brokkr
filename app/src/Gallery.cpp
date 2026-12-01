#include "Gallery.h"

#include "AppSettings.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QUrl>

Gallery::Gallery(AppSettings* settings, QObject* parent) : QAbstractListModel(parent), settings_(settings)
{
    debounce_.setSingleShot(true);
    debounce_.setInterval(300);
    connect(&debounce_, &QTimer::timeout, this, &Gallery::rescan);
    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] { debounce_.start(); });
    connect(settings_, &AppSettings::outputFolderChanged, this, &Gallery::rescan);
    rescan();
}

void Gallery::watch()
{
    if (!watcher_.directories().isEmpty()) watcher_.removePaths(watcher_.directories());
    const QString dir = settings_->outputFolder();
    QDir().mkpath(dir);
    watcher_.addPath(dir);
}

void Gallery::rescan()
{
    watch();
    QDir dir(settings_->outputFolder());
    QFileInfoList files = dir.entryInfoList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.webp"),
                                             QStringLiteral("*.mp4")},
                                            QDir::Files, QDir::Time);
    beginResetModel();
    files_ = files;
    endResetModel();
    emit countChanged();
}

int Gallery::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : int(files_.size()); }

QVariant Gallery::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= files_.size()) return {};
    const QFileInfo& f = files_[index.row()];
    switch (role) {
    case PathRole: return f.absoluteFilePath();
    case UrlRole: return QUrl::fromLocalFile(f.absoluteFilePath());
    case NameRole: return f.fileName();
    case ModifiedRole: return f.lastModified();
    case VideoRole: return isVideo(f.absoluteFilePath());
    }
    return {};
}

QHash<int, QByteArray> Gallery::roleNames() const
{
    return {{PathRole, "path"}, {UrlRole, "url"}, {NameRole, "fileName"}, {ModifiedRole, "modified"}, {VideoRole, "isVideo"}};
}

bool Gallery::isVideo(const QString& path)
{
    return path.endsWith(QLatin1String(".mp4"), Qt::CaseInsensitive);
}

QString Gallery::sidecarOf(const QString& path)
{
    const QFileInfo f(path);
    return f.path() + QLatin1Char('/') + f.completeBaseName() + QStringLiteral(".brokkr.json");
}

QVariantMap Gallery::readInfo(const QString& path)
{
    if (isVideo(path)) {       // a video's settings live in the file beside it
        QFile side(sidecarOf(path));
        if (!side.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(side.readAll()).object().toVariantMap();
    }
    QImageReader reader(path);
    const QString meta = reader.text(QStringLiteral("brokkr"));
    QVariantMap out;
    if (!meta.isEmpty())
        out = QJsonDocument::fromJson(meta.toUtf8()).object().toVariantMap();
    const QString params = reader.text(QStringLiteral("parameters"));
    if (!params.isEmpty()) out.insert(QStringLiteral("parameters"), params);
    return out;
}

QVariantMap Gallery::info(const QString& path) const { return readInfo(path); }

bool Gallery::remove(const QString& path)
{
    if (!QFile::moveToTrash(path) && !QFile::remove(path))
        return false;
    if (isVideo(path) && QFile::exists(sidecarOf(path)) && !QFile::moveToTrash(sidecarOf(path)))
        QFile::remove(sidecarOf(path));
    rescan();
    return true;
}

void Gallery::reveal(const QString& path) const
{
    QProcess::startDetached(QStringLiteral("explorer.exe"), {QStringLiteral("/select,"), QDir::toNativeSeparators(path)});
}

void Gallery::copyImage(const QString& path) const
{
    const QImage img(path);
    if (!img.isNull()) QGuiApplication::clipboard()->setImage(img);
}

void Gallery::openExternally(const QString& path) const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString Gallery::urlToPath(const QUrl& url) const { return url.isLocalFile() ? url.toLocalFile() : url.toString(); }
