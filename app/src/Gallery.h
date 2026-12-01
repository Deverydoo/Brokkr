#pragma once

#include <QAbstractListModel>
#include <QFileInfoList>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QVariantMap>

class AppSettings;

// The pictures in the output folder, newest first. Each PNG carries what made
// it (the `brokkr` text chunk), so "use these settings" works on any of them.
class Gallery : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role { PathRole = Qt::UserRole + 1, UrlRole, NameRole, ModifiedRole, VideoRole };

    explicit Gallery(AppSettings* settings, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(files_.size()); }

    Q_INVOKABLE void rescan();
    /// What made @p path: {prompt, negative, model, modelName, seed, width, height, steps, guidance, strength,
    /// parameters}. Empty for a picture Brokkr didn't make.
    Q_INVOKABLE QVariantMap info(const QString& path) const;
    Q_INVOKABLE bool remove(const QString& path);      // to the Recycle Bin
    Q_INVOKABLE void reveal(const QString& path) const;
    Q_INVOKABLE void copyImage(const QString& path) const;
    Q_INVOKABLE QString urlToPath(const QUrl& url) const;

    static QVariantMap readInfo(const QString& path);
    static bool isVideo(const QString& path);
    static QString sidecarOf(const QString& path);      // "<name>.brokkr.json" beside a video
    Q_INVOKABLE void openExternally(const QString& path) const;   // the system player (with sound)

signals:
    void countChanged();

private:
    void watch();

    AppSettings* settings_;
    QFileInfoList files_;
    QFileSystemWatcher watcher_;
    QTimer debounce_;
};
