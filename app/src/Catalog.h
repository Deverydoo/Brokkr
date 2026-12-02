#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QVariantMap>
#include <QVector>

class AppSettings;
class Downloads;

// The models Brokkr knows (catalog/models.json, built in), whether each is on
// disk, and their downloads. Files live in <models folder>/<folder>/<name>
// (ComfyUI's layout): a file two models share is downloaded once and removed
// only with the last model that uses it.
class Catalog : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QVariantList installed READ installed NOTIFY installedChanged)      // image and video models
    Q_PROPERTY(QVariantList upscalers READ upscalers NOTIFY installedChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    enum Role {
        IdRole = Qt::UserRole + 1, NameRole, FamilyRole, DescriptionRole, AbilitiesRole, VramRole,
        LicenseNameRole, LicenseUrlRole, CommercialRole, SizeRole, SizeTextRole, StateRole,
        ProgressRole, ProgressTextRole, ErrorRole,
    };

    Catalog(AppSettings* settings, Downloads* downloads, QObject* parent = nullptr);

    /// Reads a catalog. False with @p error if it isn't one.
    bool load(const QByteArray& json, QString* error = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QVariantList installed() const;     // [{id, name, abilities, ui, defaults}] of models fully on disk
    QVariantList upscalers() const;     // the same for upscalers
    bool busy() const;

    Q_INVOKABLE void download(const QString& id);
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void remove(const QString& id);
    Q_INVOKABLE void refresh();         // look at the disk again
    Q_INVOKABLE QVariantMap model(const QString& id) const;   // the catalog entry, for the UI

    bool isInstalled(const QString& id) const;
    /// The worker's `load` model: {key, options} with full paths. Empty if not installed.
    QJsonObject loadSpec(const QString& id) const;

    QString filePath(const QString& fileId) const;

signals:
    void installedChanged();
    void busyChanged();
    void message(const QString& text);   // download results worth telling the user

private:
    struct FileInfo { QString id, folder, name, url, sha256; qint64 size = 0; };
    struct Model {
        QJsonObject json;
        QString id, name;
        QStringList fileIds;
        QString state = QStringLiteral("missing");   // missing, partial, installed, downloading
        double progress = 0;
        QString progressText, error;
    };

    void updateStates();
    void onProgress(const QString& id, qint64 received, qint64 total, const QString& file, int index, int count, bool verifying);
    void onFinished(const QString& id, bool ok, bool cancelled, const QString& error);
    int rowOf(const QString& id) const;

    AppSettings* settings_;
    Downloads* downloads_;
    QHash<QString, FileInfo> files_;
    QVector<Model> models_;
};
