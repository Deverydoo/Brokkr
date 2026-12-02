#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

class AppSettings;
class Catalog;

// Runs BrokkrWorker.exe (engine/PROTOCOL.md) and turns the Create page's form
// into its commands. The worker starts on the first request and keeps the
// model loaded; after the idle time in Settings it is ended, which frees all
// of its VRAM (games and other GPU apps get the card back).
class Generator : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)            // stopped, starting, loading, ready, generating
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)    // 0..1, -1 unknown
    Q_PROPERTY(QString previewUrl READ previewUrl NOTIFY previewChanged)
    Q_PROPERTY(QStringList sessionImages READ sessionImages NOTIFY sessionImagesChanged)  // newest first
    Q_PROPERTY(QString engineInfo READ engineInfo NOTIFY engineInfoChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)

public:
    Generator(AppSettings* settings, Catalog* catalog, QObject* parent = nullptr);
    ~Generator() override;

    QString state() const { return state_; }
    QString status() const { return status_; }
    double progress() const { return progress_; }
    QString previewUrl() const { return previewUrl_; }
    QStringList sessionImages() const { return sessionImages_; }
    QString engineInfo() const { return engineInfo_; }
    bool busy() const { return state_ != QLatin1String("stopped") && state_ != QLatin1String("ready"); }

    /// Start a generation from the Create page's form:
    /// {model, prompt, negative, width, height, steps, guidance, seed, count, refs:[paths], initImage, strength,
    ///  seconds, loras:[{name, path, strength}]}.
    /// False with a message (signal) when it can't start.
    Q_INVOKABLE bool generate(const QVariantMap& form);
    /// Upscale the picture at @p path with the installed upscaler @p upscalerId,
    /// by the factor in Settings. The new PNG lands in the output folder.
    Q_INVOKABLE bool upscale(const QString& path, const QString& upscalerId);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void freeGpu();          // end the worker now

    /// The worker's generate command for @p form (public for the tests).
    static QJsonObject buildRequest(const QVariantMap& form, const QVariantMap& model, const QString& id,
                                    const QString& outputDir);
    /// The worker's upscale command (public for the tests).
    static QJsonObject buildUpscaleRequest(const QString& path, const QJsonObject& spec, const QVariantMap& upscaler,
                                           int scale, const QString& id, const QString& outputDir);

signals:
    void stateChanged();
    void statusChanged();
    void progressChanged();
    void previewChanged();
    void sessionImagesChanged();
    void engineInfoChanged();
    void imageSaved(const QString& path);
    void message(const QString& text);   // errors and notices for the user

private:
    bool ensureWorker();
    void send(const QJsonObject& cmd);
    void onStdout();
    void onEvent(const QJsonObject& ev);
    void onExited(int code, QProcess::ExitStatus status);
    void setState(const QString& s);
    void setStatus(const QString& s);
    void setProgress(double p);
    void finishRequest();

    AppSettings* settings_;
    Catalog* catalog_;
    QPointer<QProcess> worker_;
    QByteArray outBuffer_;
    QString state_ = QStringLiteral("stopped");
    QString status_;
    double progress_ = 0;
    QString previewUrl_;
    int previewCount_ = 0;
    QStringList sessionImages_;
    QString engineInfo_;
    QString loadedKey_;
    QString requestId_;
    bool requestFailed_ = false;
    int requestCounter_ = 0;
    QTimer idle_;
    bool quitting_ = false;
};
