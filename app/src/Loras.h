#pragma once

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class AppSettings;

// The LoRAs in <models folder>/loras (ComfyUI's folder, subfolders too):
// small add-ons that teach a model a style, a character or a subject.
// Brokkr doesn't download them; people put .safetensors files there.
class Loras : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)    // [{name, path, size, base, trigger}]
    Q_PROPERTY(QString folder READ folder NOTIFY itemsChanged)

public:
    explicit Loras(AppSettings* settings, QObject* parent = nullptr);

    QVariantList items() const { return items_; }
    QString folder() const;

    Q_INVOKABLE void refresh();          // look at the folder again
    Q_INVOKABLE void openFolder();       // made first if it isn't there yet
    /// The LoRA called @p name ("style" or "sub/style"), or an empty map.
    Q_INVOKABLE QVariantMap find(const QString& name) const;

    /// What a .safetensors file says about itself: the model it was made for
    /// ("base") and the words that call it up ("trigger"), when it says.
    static QVariantMap readInfo(const QString& path);

signals:
    void itemsChanged();

private:
    AppSettings* settings_;
    QVariantList items_;
};
