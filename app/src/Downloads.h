#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVector>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

// Every model download (ported from Loki Studio's ModelDownloads). One job at
// a time. Each file:
//   - streams to "<file>.part" (nothing held in memory), every write checked;
//   - a .part left by a failed attempt is resumed with a Range request;
//   - free space is checked against what is still to come before writing;
//   - the size is checked, then the SHA-256 (when the catalog gives one, on a
//     background thread), and only then renamed to its own name.
// So a file under its own name is always complete and correct. A stalled
// connection (no data for a minute) fails and keeps its .part. Cancel removes it.
class Downloads : public QObject
{
    Q_OBJECT

public:
    struct File
    {
        QUrl url;
        QString dest;               // the file's own name; written as dest + ".part"
        qint64 expectedSize = 0;    // 0: take the server's
        QString sha256;             // lower-case hex; empty: not checked
    };
    struct Job
    {
        QString id;
        QString displayName;
        QVector<File> files;
    };

    explicit Downloads(QObject* parent = nullptr);

    bool start(const Job& job, QString* why = nullptr);
    void cancel();

    bool isBusy() const { return !job_.id.isEmpty(); }
    QString currentId() const { return job_.id; }

    /// A Hugging Face access token, sent (as a Bearer header) only to huggingface.co.
    void setHfToken(const QString& token) { hfToken_ = token; }

    // Tests.
    void setStallTimeout(int ms) { stallMs_ = ms; }
    void setReserveBytes(qint64 bytes) { reserve_ = bytes; }

    static QString partPath(const QString& dest) { return dest + QStringLiteral(".part"); }
    static QString formatBytes(qint64 bytes);

signals:
    void started(const QString& id);
    /// The current file: @p received of @p total bytes (total 0 if unknown).
    /// @p verifying: the file is downloaded and its checksum is being checked.
    void progress(const QString& id, qint64 received, qint64 total, const QString& file, int index, int count, bool verifying);
    void finished(const QString& id, bool ok, bool cancelled, const QString& error);

private:
    void nextFile();
    bool checkHeaders();
    void onReadyRead();
    void onFinished();
    void endFile();
    void verifyAndInstall(const File& f, const QString& part);
    void finish(bool ok, bool cancelled, const QString& error);

    QNetworkAccessManager* net_ = nullptr;
    Job job_;
    int index_ = 0;
    QPointer<QNetworkReply> reply_;
    QFile* part_ = nullptr;
    qint64 offset_ = 0;
    qint64 total_ = 0;
    bool headersChecked_ = false;
    QString fileError_;
    bool cancelled_ = false;
    bool keepPart_ = false;
    bool retried_ = false;
    int verifyGeneration_ = 0;      // a cancel during a checksum makes its result stale
    QTimer stall_;
    int stallMs_ = 60 * 1000;
    qint64 reserve_ = 512LL * 1024 * 1024;
    QString hfToken_;
};
