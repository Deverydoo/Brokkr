#include "AppSettings.h"

#include <QDesktopServices>
#include <QDir>
#include <QStandardPaths>
#include <QUrl>

#ifdef _WIN32
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib, "crypt32.lib")
#endif

namespace {

QByteArray protect(const QByteArray& plain)
{
#ifdef _WIN32
    DATA_BLOB in{DWORD(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.constData()))};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Brokkr", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return {};
    QByteArray result(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    LocalFree(out.pbData);
    return result;
#else
    Q_UNUSED(plain);
    return {};      // never stored in plain text
#endif
}

QByteArray unprotect(const QByteArray& sealed)
{
#ifdef _WIN32
    DATA_BLOB in{DWORD(sealed.size()), reinterpret_cast<BYTE*>(const_cast<char*>(sealed.constData()))};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
        return {};
    QByteArray result(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return result;
#else
    Q_UNUSED(sealed);
    return {};
#endif
}

}  // namespace

AppSettings::AppSettings(QObject* parent) : QObject(parent) {}

QString AppSettings::theme() const { return s_.value("theme", "Forge").toString(); }
void AppSettings::setTheme(const QString& name)
{
    if (name == theme()) return;
    s_.setValue("theme", name);
    emit themeChanged();
}

QString AppSettings::defaultModelsFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath("Brokkr/Models");
}
QString AppSettings::modelsFolder() const { return s_.value("modelsFolder", defaultModelsFolder()).toString(); }
void AppSettings::setModelsFolder(const QString& path)
{
    const QString p = QDir::cleanPath(path);
    if (p.isEmpty() || p == modelsFolder()) return;
    s_.setValue("modelsFolder", p);
    emit modelsFolderChanged();
}

QString AppSettings::defaultOutputFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath("Brokkr");
}
QString AppSettings::outputFolder() const { return s_.value("outputFolder", defaultOutputFolder()).toString(); }
void AppSettings::setOutputFolder(const QString& path)
{
    const QString p = QDir::cleanPath(path);
    if (p.isEmpty() || p == outputFolder()) return;
    s_.setValue("outputFolder", p);
    emit outputFolderChanged();
}

QString AppSettings::hfToken() const
{
    return QString::fromUtf8(unprotect(s_.value("hfToken").toByteArray()));
}
void AppSettings::setHfToken(const QString& token)
{
    const QString t = token.trimmed();
    if (t.isEmpty()) s_.remove("hfToken");
    else s_.setValue("hfToken", protect(t.toUtf8()));
    emit hfTokenChanged();
}

int AppSettings::upscaleBy() const { return s_.value("upscaleBy", 2).toInt() >= 4 ? 4 : 2; }

void AppSettings::setUpscaleBy(int factor)
{
    factor = factor >= 4 ? 4 : 2;
    if (factor == upscaleBy()) return;
    s_.setValue("upscaleBy", factor);
    emit upscaleByChanged();
}

int AppSettings::idleUnloadMinutes() const { return s_.value("idleUnloadMinutes", 10).toInt(); }
void AppSettings::setIdleUnloadMinutes(int minutes)
{
    if (minutes == idleUnloadMinutes()) return;
    s_.setValue("idleUnloadMinutes", qMax(0, minutes));
    emit idleUnloadMinutesChanged();
}

QString AppSettings::lastModel() const { return s_.value("lastModel").toString(); }
void AppSettings::setLastModel(const QString& id)
{
    if (id == lastModel()) return;
    s_.setValue("lastModel", id);
    emit lastModelChanged();
}

QVariantMap AppSettings::lastForm() const { return s_.value("lastForm").toMap(); }
void AppSettings::setLastForm(const QVariantMap& form)
{
    s_.setValue("lastForm", form);
    emit lastFormChanged();
}

QString AppSettings::toLocalPath(const QUrl& url) const { return QDir::cleanPath(url.toLocalFile()); }

void AppSettings::openFolder(const QString& path) const
{
    QDir().mkpath(path);
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}
