#include "Catalog.h"

#include "AppSettings.h"
#include "Downloads.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

Catalog::Catalog(AppSettings* settings, Downloads* downloads, QObject* parent)
    : QAbstractListModel(parent), settings_(settings), downloads_(downloads)
{
    connect(downloads_, &Downloads::progress, this, &Catalog::onProgress);
    connect(downloads_, &Downloads::finished, this, &Catalog::onFinished);
    connect(settings_, &AppSettings::modelsFolderChanged, this, &Catalog::refresh);
}

bool Catalog::load(const QByteArray& json, QString* error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject()) {
        if (error) *error = pe.errorString();
        return false;
    }
    const QJsonObject root = doc.object();
    QHash<QString, FileInfo> files;
    const QJsonObject fileMap = root.value("files").toObject();
    for (auto it = fileMap.begin(); it != fileMap.end(); ++it) {
        const QJsonObject f = it.value().toObject();
        FileInfo fi{it.key(), f.value("folder").toString(), f.value("name").toString(), f.value("url").toString(),
                    f.value("sha256").toString().toLower(), f.value("size").toInteger()};
        // A name can't climb out of its folder.
        if (fi.folder.contains("..") || fi.name.contains("..") || fi.name.contains('/') || fi.name.contains('\\')
            || fi.name.isEmpty() || fi.url.isEmpty()) {
            if (error) *error = QStringLiteral("bad file entry %1").arg(it.key());
            return false;
        }
        files.insert(it.key(), fi);
    }
    QVector<Model> models;
    for (const QJsonValue& v : root.value("models").toArray()) {
        const QJsonObject m = v.toObject();
        Model model;
        model.json = m;
        model.id = m.value("id").toString();
        model.name = m.value("name").toString();
        const QJsonObject comps = m.value("components").toObject();
        for (auto it = comps.begin(); it != comps.end(); ++it) {
            const QString fid = it.value().toString();
            if (!files.contains(fid)) {
                if (error) *error = QStringLiteral("%1 uses an unknown file %2").arg(model.id, fid);
                return false;
            }
            model.fileIds << fid;
        }
        if (model.id.isEmpty() || model.fileIds.isEmpty()) {
            if (error) *error = QStringLiteral("a model without an id or files");
            return false;
        }
        models << model;
    }
    beginResetModel();
    files_ = files;
    models_ = models;
    endResetModel();
    updateStates();
    return true;
}

QString Catalog::filePath(const QString& fileId) const
{
    const FileInfo f = files_.value(fileId);
    return QDir(settings_->modelsFolder()).filePath(f.folder + QLatin1Char('/') + f.name);
}

void Catalog::refresh() { updateStates(); }

void Catalog::updateStates()
{
    const QString downloading = downloads_->currentId();
    for (int row = 0; row < models_.size(); ++row) {
        Model& m = models_[row];
        int have = 0;
        for (const QString& fid : m.fileIds) {
            const QFileInfo fi(filePath(fid));
            if (fi.exists() && (files_[fid].size <= 0 || fi.size() == files_[fid].size)) ++have;
        }
        const QString state = m.id == downloading ? QStringLiteral("downloading")
                            : have == m.fileIds.size() ? QStringLiteral("installed")
                            : have > 0 ? QStringLiteral("partial") : QStringLiteral("missing");
        if (state != m.state) {
            m.state = state;
            emit dataChanged(index(row), index(row));
        }
    }
    emit installedChanged();
}

int Catalog::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : int(models_.size()); }

QVariant Catalog::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= models_.size()) return {};
    const Model& m = models_[index.row()];
    const QJsonObject lic = m.json.value("license").toObject();
    switch (role) {
    case IdRole: return m.id;
    case NameRole: return m.name;
    case FamilyRole: return m.json.value("family").toString();
    case DescriptionRole: return m.json.value("description").toString();
    case AbilitiesRole: return m.json.value("abilities").toArray().toVariantList();
    case VramRole: return m.json.value("vramGb").toInt();
    case LicenseNameRole: return lic.value("name").toString();
    case LicenseUrlRole: return lic.value("url").toString();
    case CommercialRole: return lic.value("commercial").toBool();
    case SizeRole:
    case SizeTextRole: {
        qint64 total = 0, missing = 0;
        for (const QString& fid : m.fileIds) {
            total += files_[fid].size;
            if (!QFileInfo::exists(filePath(fid))) missing += files_[fid].size;
        }
        if (role == SizeRole) return total;
        return missing > 0 && missing < total
                   ? QStringLiteral("%1 (%2 still to download)").arg(Downloads::formatBytes(total), Downloads::formatBytes(missing))
                   : Downloads::formatBytes(total);
    }
    case StateRole: return m.state;
    case ProgressRole: return m.progress;
    case ProgressTextRole: return m.progressText;
    case ErrorRole: return m.error;
    }
    return {};
}

QHash<int, QByteArray> Catalog::roleNames() const
{
    return {{IdRole, "modelId"}, {NameRole, "name"}, {FamilyRole, "family"}, {DescriptionRole, "description"},
            {AbilitiesRole, "abilities"}, {VramRole, "vramGb"}, {LicenseNameRole, "licenseName"},
            {LicenseUrlRole, "licenseUrl"}, {CommercialRole, "commercial"}, {SizeRole, "size"},
            {SizeTextRole, "sizeText"}, {StateRole, "modelState"}, {ProgressRole, "progress"},
            {ProgressTextRole, "progressText"}, {ErrorRole, "error"}};
}

QVariantList Catalog::installed() const
{
    QVariantList out;
    for (const Model& m : models_)
        if (m.state == QLatin1String("installed") && m.json.value("kind").toString() != QLatin1String("upscaler"))
            out << model(m.id);
    return out;
}

QVariantList Catalog::upscalers() const
{
    QVariantList out;
    for (const Model& m : models_)
        if (m.state == QLatin1String("installed") && m.json.value("kind").toString() == QLatin1String("upscaler"))
            out << model(m.id);
    return out;
}

bool Catalog::busy() const { return downloads_->isBusy(); }

bool Catalog::isInstalled(const QString& id) const
{
    const int row = rowOf(id);
    return row >= 0 && models_[row].state == QLatin1String("installed");
}

QVariantMap Catalog::model(const QString& id) const
{
    const int row = rowOf(id);
    if (row < 0) return {};
    QVariantMap m = models_[row].json.toVariantMap();
    m.insert("state", models_[row].state);
    return m;
}

int Catalog::rowOf(const QString& id) const
{
    for (int i = 0; i < models_.size(); ++i)
        if (models_[i].id == id) return i;
    return -1;
}

QJsonObject Catalog::loadSpec(const QString& id) const
{
    const int row = rowOf(id);
    if (row < 0 || !isInstalled(id)) return {};
    const Model& m = models_[row];
    QJsonObject options = m.json.value("options").toObject();
    const QJsonObject comps = m.json.value("components").toObject();
    for (auto it = comps.begin(); it != comps.end(); ++it)
        options.insert(it.key(), QDir::toNativeSeparators(filePath(it.value().toString())));
    // The key changes when the files or options do, so a changed catalog reloads.
    return {{"key", m.id + QLatin1Char(':') + QString::number(qHash(QJsonDocument(options).toJson()))},
            {"options", options}};
}

void Catalog::download(const QString& id)
{
    const int row = rowOf(id);
    if (row < 0) return;
    Downloads::Job job;
    job.id = id;
    job.displayName = models_[row].name;
    for (const QString& fid : models_[row].fileIds) {
        const FileInfo& f = files_[fid];
        job.files.push_back({QUrl(f.url), filePath(fid), f.size, f.sha256});
    }
    downloads_->setHfToken(settings_->hfToken());
    QString why;
    models_[row].error.clear();
    if (!downloads_->start(job, &why)) {
        models_[row].error = why;
        emit dataChanged(index(row), index(row));
        emit message(why);
        return;
    }
    models_[row].progress = 0;
    models_[row].progressText = QStringLiteral("Starting");
    updateStates();
    emit busyChanged();
}

void Catalog::cancelDownload() { downloads_->cancel(); }

void Catalog::remove(const QString& id)
{
    const int row = rowOf(id);
    if (row < 0 || downloads_->currentId() == id) return;
    // Files another installed (or partly installed) model also uses stay.
    QSet<QString> keep;
    for (const Model& m : models_)
        if (m.id != id && m.state != QLatin1String("missing"))
            for (const QString& fid : m.fileIds) keep.insert(fid);
    for (const QString& fid : models_[row].fileIds) {
        if (keep.contains(fid)) continue;
        QFile::remove(filePath(fid));
        QFile::remove(Downloads::partPath(filePath(fid)));
    }
    updateStates();
}

void Catalog::onProgress(const QString& id, qint64 received, qint64 total, const QString& file, int index, int count, bool verifying)
{
    const int row = rowOf(id);
    if (row < 0) return;
    Model& m = models_[row];
    m.progress = total > 0 ? double(received) / double(total) : 0;
    const QString part = count > 1 ? QStringLiteral(" (file %1 of %2)").arg(index + 1).arg(count) : QString();
    m.progressText = verifying
        ? QStringLiteral("Checking %1%2").arg(file, part)
        : total > 0 ? QStringLiteral("%1 of %2: %3%4").arg(Downloads::formatBytes(received), Downloads::formatBytes(total), file, part)
                    : QStringLiteral("%1: %2%3").arg(Downloads::formatBytes(received), file, part);
    emit dataChanged(this->index(row), this->index(row), {ProgressRole, ProgressTextRole});
}

void Catalog::onFinished(const QString& id, bool ok, bool cancelled, const QString& error)
{
    const int row = rowOf(id);
    if (row >= 0) {
        models_[row].error = (ok || cancelled) ? QString() : error;
        models_[row].progressText.clear();
        models_[row].progress = 0;
        models_[row].state = QStringLiteral("missing");   // recomputed below
    }
    updateStates();
    emit busyChanged();
    if (row >= 0) {
        emit dataChanged(index(row), index(row));
        if (ok) emit message(QStringLiteral("%1 is ready.").arg(models_[row].name));
        else if (!cancelled) emit message(error);
    }
}
