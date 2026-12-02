#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QVariantMap>

// The user's choices, kept between runs (QSettings, in the registry under
// Chaos Rift Entertainment\Brokkr). The Hugging Face token is kept encrypted
// for this Windows account (DPAPI), never in plain text.
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString modelsFolder READ modelsFolder WRITE setModelsFolder NOTIFY modelsFolderChanged)
    Q_PROPERTY(QString outputFolder READ outputFolder WRITE setOutputFolder NOTIFY outputFolderChanged)
    Q_PROPERTY(bool hasHfToken READ hasHfToken NOTIFY hfTokenChanged)
    Q_PROPERTY(int idleUnloadMinutes READ idleUnloadMinutes WRITE setIdleUnloadMinutes NOTIFY idleUnloadMinutesChanged)
    Q_PROPERTY(int upscaleBy READ upscaleBy WRITE setUpscaleBy NOTIFY upscaleByChanged)
    Q_PROPERTY(QString lastModel READ lastModel WRITE setLastModel NOTIFY lastModelChanged)
    Q_PROPERTY(QVariantMap lastForm READ lastForm WRITE setLastForm NOTIFY lastFormChanged)

public:
    explicit AppSettings(QObject* parent = nullptr);

    QString theme() const;
    void setTheme(const QString& name);

    QString modelsFolder() const;
    void setModelsFolder(const QString& path);
    static QString defaultModelsFolder();

    QString outputFolder() const;
    void setOutputFolder(const QString& path);
    static QString defaultOutputFolder();

    bool hasHfToken() const { return !hfToken().isEmpty(); }
    QString hfToken() const;
    Q_INVOKABLE void setHfToken(const QString& token);   // empty removes it

    int idleUnloadMinutes() const;     // 0: keep the model loaded until Brokkr closes
    void setIdleUnloadMinutes(int minutes);

    int upscaleBy() const;             // 2 or 4
    void setUpscaleBy(int factor);

    QString lastModel() const;
    void setLastModel(const QString& id);

    QVariantMap lastForm() const;      // the Create page's last settings
    void setLastForm(const QVariantMap& form);

    Q_INVOKABLE QString toLocalPath(const QUrl& url) const;   // for folder dialogs
    Q_INVOKABLE void openFolder(const QString& path) const;

signals:
    void themeChanged();
    void modelsFolderChanged();
    void outputFolderChanged();
    void hfTokenChanged();
    void idleUnloadMinutesChanged();
    void upscaleByChanged();
    void lastModelChanged();
    void lastFormChanged();

private:
    mutable QSettings s_;
};
