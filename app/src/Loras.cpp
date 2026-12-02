#include "Loras.h"

#include "AppSettings.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

Loras::Loras(AppSettings* settings, QObject* parent) : QObject(parent), settings_(settings)
{
    connect(settings_, &AppSettings::modelsFolderChanged, this, &Loras::refresh);
    refresh();
}

QString Loras::folder() const
{
    return QDir(settings_->modelsFolder()).filePath(QStringLiteral("loras"));
}

QVariantMap Loras::readInfo(const QString& path)
{
    // A .safetensors file starts with the length of its JSON header (8 bytes,
    // little-endian), then the header; "__metadata__" holds the trainer's notes.
    QVariantMap out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QByteArray len = f.read(8);
    if (len.size() != 8) return out;
    quint64 n = 0;
    for (int i = 7; i >= 0; --i) n = (n << 8) | quint8(len[i]);
    if (n < 2 || n > 64ull * 1024 * 1024) return out;     // not a header Brokkr will read
    const QJsonObject meta = QJsonDocument::fromJson(f.read(qint64(n))).object().value("__metadata__").toObject();

    // Trainers name the base model in different keys (kohya's ss_*, the modelspec standard).
    QString base = meta.value("modelspec.architecture").toString();
    if (base.endsWith(QLatin1String("/lora"))) base.chop(5);
    if (base.isEmpty()) base = meta.value("ss_base_model_version").toString();
    if (base.isEmpty()) base = QFileInfo(meta.value("ss_sd_model_name").toString()).completeBaseName();
    out.insert("base", base);

    QString trigger = meta.value("modelspec.trigger_phrase").toString();
    if (trigger.isEmpty()) {
        // kohya and ai-toolkit name the training folder "<repeats>_<trigger words>";
        // with one folder, that's the phrase the LoRA answers to.
        const QJsonObject folders = QJsonDocument::fromJson(meta.value("ss_tag_frequency").toString().toUtf8()).object();
        if (folders.size() == 1) {
            const QString f = folders.keys().first();
            const qsizetype us = f.indexOf(QLatin1Char('_'));
            bool repeats = false;
            if (us > 0) f.left(us).toInt(&repeats);
            if (repeats) trigger = f.mid(us + 1).trimmed();
        }
    }
    out.insert("trigger", trigger);
    return out;
}

void Loras::refresh()
{
    QVariantList found;
    const QDir root(folder());
    QDirIterator it(root.path(), {QStringLiteral("*.safetensors")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        QString name = root.relativeFilePath(fi.absoluteFilePath());
        name.chop(QStringLiteral(".safetensors").size());
        QVariantMap item = readInfo(fi.absoluteFilePath());
        item.insert("name", name);
        item.insert("path", QDir::toNativeSeparators(fi.absoluteFilePath()));
        item.insert("size", fi.size());
        found << item;
    }
    std::sort(found.begin(), found.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("name").toString().compare(b.toMap().value("name").toString(), Qt::CaseInsensitive) < 0;
    });
    if (found == items_) return;
    items_ = found;
    emit itemsChanged();
}

void Loras::openFolder()
{
    QDir().mkpath(folder());
    settings_->openFolder(folder());
}

QVariantMap Loras::find(const QString& name) const
{
    for (const QVariant& v : items_)
        if (v.toMap().value("name").toString().compare(name, Qt::CaseInsensitive) == 0)
            return v.toMap();
    return {};
}
