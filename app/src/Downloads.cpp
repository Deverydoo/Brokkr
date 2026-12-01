#include "Downloads.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRegularExpression>
#include <QStorageInfo>

#include <thread>

Q_LOGGING_CATEGORY(lcDownloads, "brokkr.downloads")

QString Downloads::formatBytes(qint64 bytes)
{
    const double b = double(bytes);
    if (b >= 1e9) return QStringLiteral("%1 GB").arg(b / 1e9, 0, 'f', 1);
    if (b >= 1e6) return QStringLiteral("%1 MB").arg(b / 1e6, 0, 'f', 0);
    if (b >= 1e3) return QStringLiteral("%1 KB").arg(b / 1e3, 0, 'f', 0);
    return QStringLiteral("%1 bytes").arg(bytes);
}

Downloads::Downloads(QObject* parent) : QObject(parent), net_(new QNetworkAccessManager(this))
{
    stall_.setSingleShot(true);
    connect(&stall_, &QTimer::timeout, this, [this] {
        if (!reply_) return;
        fileError_ = QStringLiteral("The download stalled (nothing arrived for %1 s). Try again: it carries on "
                                    "from where it stopped.").arg(stallMs_ / 1000);
        keepPart_ = true;
        reply_->abort();
    });
}

bool Downloads::start(const Job& job, QString* why)
{
    auto refuse = [why](const QString& w) { if (why) *why = w; return false; };
    if (isBusy())
        return refuse(QStringLiteral("%1 is downloading. Let it finish or cancel it first.").arg(job_.displayName));
    if (job.id.isEmpty() || job.files.isEmpty()) return refuse(QStringLiteral("Nothing to download."));
    for (const File& f : job.files)
        if (!QDir().mkpath(QFileInfo(f.dest).absolutePath()))
            return refuse(QStringLiteral("Can't make the folder %1.").arg(QDir::toNativeSeparators(QFileInfo(f.dest).absolutePath())));
    job_ = job;
    index_ = 0;
    cancelled_ = false;
    retried_ = false;
    qCInfo(lcDownloads) << "Downloading" << job_.displayName << job_.files.size() << "files";
    emit started(job_.id);
    nextFile();
    return true;
}

void Downloads::cancel()
{
    if (!isBusy()) return;
    cancelled_ = true;
    if (reply_) reply_->abort();
    else finish(false, true, QString());     // between files, or checking a checksum
}

void Downloads::nextFile()
{
    // A file under its own name is complete (only checked files get it).
    while (index_ < job_.files.size()) {
        const File& f = job_.files[index_];
        const QFileInfo have(f.dest);
        if (!have.exists() || have.size() <= 0 || (f.expectedSize > 0 && have.size() != f.expectedSize))
            break;
        ++index_;
    }
    if (index_ >= job_.files.size()) {
        finish(true, false, QString());
        return;
    }

    const File& f = job_.files[index_];
    const QString part = partPath(f.dest);
    part_ = new QFile(part, this);
    if (!part_->open(QIODevice::WriteOnly | QIODevice::Append)) {
        const QString err = part_->errorString();
        finish(false, false, QStringLiteral("Can't write %1: %2").arg(QDir::toNativeSeparators(part), err));
        return;
    }
    offset_ = part_->size();
    total_ = 0;
    headersChecked_ = false;
    fileError_.clear();
    keepPart_ = false;

    QNetworkRequest request(f.url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Brokkr"));
    if (!hfToken_.isEmpty() && f.url.host().compare(QLatin1String("huggingface.co"), Qt::CaseInsensitive) == 0)
        request.setRawHeader("Authorization", "Bearer " + hfToken_.toUtf8());
    if (offset_ > 0) {
        request.setRawHeader("Range", QByteArray("bytes=") + QByteArray::number(offset_) + "-");
        qCInfo(lcDownloads) << "Resuming" << QFileInfo(f.dest).fileName() << "at" << formatBytes(offset_);
    }
    reply_ = net_->get(request);
    reply_->setReadBufferSize(8 * 1024 * 1024);
    connect(reply_, &QNetworkReply::readyRead, this, &Downloads::onReadyRead);
    connect(reply_, &QNetworkReply::finished, this, &Downloads::onFinished);
    stall_.start(stallMs_);
    emit progress(job_.id, offset_, f.expectedSize, QFileInfo(f.dest).fileName(), index_, job_.files.size(), false);
}

bool Downloads::checkHeaders()
{
    headersChecked_ = true;
    const File& f = job_.files[index_];
    const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const qint64 length = reply_->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    // An error page is never written into the .part.
    if (status != 200 && status != 206) {
        if (status == 401 || status == 403)
            fileError_ = QStringLiteral("%1 needs a Hugging Face account: accept the model's terms on its page, "
                                        "then add an access token in Settings.").arg(QFileInfo(f.dest).fileName());
        else
            fileError_ = QStringLiteral("%1 didn't download: the server answered %2.")
                             .arg(QFileInfo(f.dest).fileName()).arg(status);
        keepPart_ = status >= 500;
        return false;
    }
    if (status == 206) {
        static const QRegularExpression range(QStringLiteral("^bytes\\s+(\\d+)-(\\d+)/(\\d+|\\*)"));
        const auto m = range.match(QString::fromLatin1(reply_->rawHeader("Content-Range")));
        if (m.hasMatch() && m.captured(1).toLongLong() != offset_) {
            fileError_ = QStringLiteral("The server sent the wrong part of %1.").arg(QFileInfo(f.dest).fileName());
            return false;
        }
        total_ = m.hasMatch() && m.captured(3) != QLatin1String("*") ? m.captured(3).toLongLong()
                 : (length > 0 ? offset_ + length : 0);
    } else {
        if (offset_ > 0) {      // the whole file again (no resume offered)
            part_->resize(0);
            part_->seek(0);
            offset_ = 0;
        }
        total_ = length > 0 ? length : 0;
    }
    if (total_ <= 0) total_ = f.expectedSize;

    if (total_ > 0) {
        const QStorageInfo disk(QFileInfo(f.dest).absolutePath());
        const qint64 need = total_ - offset_;
        if (disk.isValid() && disk.bytesAvailable() >= 0 && disk.bytesAvailable() < need + reserve_) {
            fileError_ = QStringLiteral("Not enough free space on %1 for %2: it needs %3 more, and %4 is free.")
                             .arg(QDir::toNativeSeparators(disk.rootPath()), job_.displayName,
                                  formatBytes(need + reserve_), formatBytes(disk.bytesAvailable()));
            keepPart_ = true;
            return false;
        }
    }
    return true;
}

void Downloads::onReadyRead()
{
    if (!reply_ || !part_) return;
    if (!headersChecked_ && !checkHeaders()) {
        reply_->abort();
        return;
    }
    stall_.start(stallMs_);
    while (reply_->bytesAvailable() > 0) {
        const QByteArray chunk = reply_->read(1024 * 1024);
        if (chunk.isEmpty()) break;
        if (part_->write(chunk) != chunk.size()) {
            fileError_ = QStringLiteral("Can't write %1: %2. Is the disk full?")
                             .arg(QFileInfo(job_.files[index_].dest).fileName(), part_->errorString());
            reply_->abort();
            return;
        }
    }
    emit progress(job_.id, part_->size(), total_, QFileInfo(job_.files[index_].dest).fileName(), index_,
                  job_.files.size(), false);
}

void Downloads::endFile()
{
    stall_.stop();
    if (reply_) {
        reply_->disconnect(this);
        reply_->deleteLater();
        reply_ = nullptr;
    }
    if (part_) {
        part_->close();
        part_->deleteLater();
        part_ = nullptr;
    }
}

void Downloads::onFinished()
{
    if (!reply_ || !part_ || index_ >= job_.files.size()) return;
    const File f = job_.files[index_];
    const QString part = partPath(f.dest);
    const QString name = QFileInfo(f.dest).fileName();

    if (reply_->error() == QNetworkReply::NoError && !headersChecked_ && fileError_.isEmpty())
        checkHeaders();
    if (reply_->error() == QNetworkReply::NoError && fileError_.isEmpty() && reply_->bytesAvailable() > 0)
        onReadyRead();
    if (!part_) return;
    const bool flushed = part_->flush();
    const QNetworkReply::NetworkError err = reply_->error();
    const int status = reply_->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString netError = reply_->errorString();
    const bool keepPart = keepPart_;
    const QString fileError = fileError_;
    endFile();

    if (cancelled_) {
        QFile::remove(part);
        finish(false, true, QString());
        return;
    }
    if (!fileError.isEmpty()) {
        if (!keepPart) QFile::remove(part);
        finish(false, false, fileError);
        return;
    }
    if (err != QNetworkReply::NoError) {
        if (status == 416 && !retried_) {      // the server won't continue this .part: start it again, once
            retried_ = true;
            QFile::remove(part);
            nextFile();
            return;
        }
        finish(false, false, QStringLiteral("%1 didn't download: %2").arg(name, netError));
        return;
    }
    if (!flushed) {
        QFile::remove(part);
        finish(false, false, QStringLiteral("Can't write %1. Is the disk full?").arg(name));
        return;
    }
    const qint64 size = QFileInfo(part).size();
    if ((total_ > 0 && size != total_) || (f.expectedSize > 0 && size != f.expectedSize)) {
        if (f.expectedSize > 0 && size > f.expectedSize) {
            QFile::remove(part);
            finish(false, false, QStringLiteral("%1 is not the expected file (%2, expected %3). The catalog may be out of date.")
                                     .arg(name, formatBytes(size), formatBytes(f.expectedSize)));
            return;
        }
        finish(false, false, QStringLiteral("%1 arrived incomplete (%2 of %3). Try again: it carries on from there.")
                                 .arg(name, formatBytes(size), formatBytes(total_ > 0 ? total_ : f.expectedSize)));
        return;
    }
    verifyAndInstall(f, part);
}

void Downloads::verifyAndInstall(const File& f, const QString& part)
{
    const QString name = QFileInfo(f.dest).fileName();
    auto install = [this, f, part, name] {
        if (QFile::exists(f.dest) && !QFile::remove(f.dest)) {
            finish(false, false, QStringLiteral("Can't replace %1: it may be in use.").arg(QDir::toNativeSeparators(f.dest)));
            return;
        }
        if (!QFile::rename(part, f.dest)) {
            finish(false, false, QStringLiteral("Can't finish %1.").arg(QDir::toNativeSeparators(f.dest)));
            return;
        }
        qCInfo(lcDownloads) << "Downloaded" << name;
        retried_ = false;
        ++index_;
        nextFile();
    };
    if (f.sha256.isEmpty()) {
        install();
        return;
    }

    // The checksum reads the whole file (gigabytes): on a thread of its own.
    const int generation = ++verifyGeneration_;
    const qint64 size = QFileInfo(part).size();
    emit progress(job_.id, 0, size, name, index_, job_.files.size(), true);
    QPointer<Downloads> self(this);
    std::thread([self, part, generation, size, expected = f.sha256.toLower(), install, name] {
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QFile file(part);
        bool readOk = file.open(QIODevice::ReadOnly);
        qint64 done = 0, lastReport = 0;
        while (readOk && !file.atEnd()) {
            const QByteArray chunk = file.read(8 * 1024 * 1024);
            if (chunk.isEmpty() && file.error() != QFileDevice::NoError) { readOk = false; break; }
            hash.addData(chunk);
            done += chunk.size();
            if (done - lastReport > 256LL * 1024 * 1024) {
                lastReport = done;
                QMetaObject::invokeMethod(self, [self, done, size, name] {
                    if (self && self->isBusy())
                        emit self->progress(self->job_.id, done, size, name, self->index_, self->job_.files.size(), true);
                }, Qt::QueuedConnection);
            }
        }
        file.close();
        const QString got = QString::fromLatin1(hash.result().toHex());
        QMetaObject::invokeMethod(self, [self, part, generation, readOk, got, expected, install, name] {
            if (!self || generation != self->verifyGeneration_ || !self->isBusy())
                return;     // cancelled meanwhile
            if (self->cancelled_) {
                QFile::remove(part);
                self->finish(false, true, QString());
                return;
            }
            if (!readOk) {
                self->finish(false, false, QStringLiteral("Couldn't read %1 to check it.").arg(name));
                return;
            }
            if (got != expected) {
                QFile::remove(part);
                self->finish(false, false, QStringLiteral("%1 arrived damaged (its checksum doesn't match). "
                                                          "Download it again.").arg(name));
                return;
            }
            install();
        }, Qt::QueuedConnection);
    }).detach();
}

void Downloads::finish(bool ok, bool cancelled, const QString& error)
{
    endFile();
    ++verifyGeneration_;
    const QString id = job_.id;
    const QString name = job_.displayName;
    job_ = Job();
    cancelled_ = false;
    if (ok) qCInfo(lcDownloads) << name << "is downloaded";
    else if (cancelled) qCInfo(lcDownloads) << name << "download cancelled";
    else qCWarning(lcDownloads) << name << error;
    emit finished(id, ok, cancelled, error);
}
