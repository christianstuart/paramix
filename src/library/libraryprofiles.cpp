#include "library/libraryprofiles.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QUuid>
#include <utility>

#include "util/cmdlineargs.h"

namespace {

QString normalizedPath(const QString& path) {
    if (path.isEmpty()) {
        return QString();
    }
    QString result = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    if (!result.endsWith(QLatin1Char('/'))) {
        result += QLatin1Char('/');
    }
    return result;
}

void setError(QString* pError, const QString& message) {
    if (pError != nullptr) {
        *pError = message;
    }
}

} // namespace

LibraryProfileManager::LibraryProfileManager(QString registryPath)
        : m_registryPath(std::move(registryPath)) {
}

QString LibraryProfileManager::defaultRegistryPath() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    return QDir(base).filePath(QStringLiteral("library_profiles.json"));
}

QString LibraryProfileManager::defaultSettingsPath() {
#if defined(__LINUX__) || defined(__BSD__)
    return normalizedPath(QDir::homePath() + QStringLiteral("/.paramix/"));
#elif defined(Q_OS_IOS)
    return normalizedPath(QStandardPaths::writableLocation(
                                  QStandardPaths::DocumentsLocation) +
            QStringLiteral("/Library/Application Support/Paramix"));
#else
    return normalizedPath(
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
#endif
}

QList<LibraryProfile> LibraryProfileManager::readStoredProfiles() const {
    QList<LibraryProfile> profiles;
    QFile file(m_registryPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return profiles;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    const QJsonArray array = document.isArray()
            ? document.array()
            : document.object().value(QStringLiteral("profiles")).toArray();
    for (const QJsonValue& value : array) {
        const QJsonObject object = value.toObject();
        LibraryProfile profile;
        profile.id = object.value(QStringLiteral("id")).toString();
        profile.name = object.value(QStringLiteral("name")).toString();
        profile.path = normalizedPath(object.value(QStringLiteral("path")).toString());
        if (!profile.path.isEmpty()) {
            profiles.append(profile);
        }
    }
    return profiles;
}

QList<LibraryProfile> LibraryProfileManager::profiles() const {
    const QString current = normalizedPath(
            CmdlineArgs::Instance().getSettingsPath());
    const QString defaultPath = defaultSettingsPath();

    QList<LibraryProfile> result;
    LibraryProfile defaultProfile;
    defaultProfile.id = QStringLiteral("default");
    defaultProfile.name = QStringLiteral("Default Library");
    defaultProfile.path = defaultPath;
    defaultProfile.isDefault = true;
    defaultProfile.current = normalizedPath(defaultPath) == current;
    result.append(defaultProfile);

    for (LibraryProfile profile : readStoredProfiles()) {
        if (profile.path == defaultPath) {
            continue;
        }
        profile.current = profile.path == current;
        result.append(profile);
    }
    return result;
}

bool LibraryProfileManager::addProfile(const QString& name,
        const QString& path,
        QString* pError) {
    const QString normalized = normalizedPath(path);
    if (normalized.isEmpty()) {
        setError(pError, QStringLiteral("Choose a folder for the new library."));
        return false;
    }
    if (!QDir().mkpath(normalized)) {
        setError(pError, QStringLiteral("Could not create the library folder."));
        return false;
    }
    if (normalized == defaultSettingsPath()) {
        setError(pError, QStringLiteral("That is the default library folder."));
        return false;
    }

    auto profiles = readStoredProfiles();
    for (const LibraryProfile& profile : std::as_const(profiles)) {
        if (profile.path == normalized) {
            setError(pError, QStringLiteral("A profile already uses that folder."));
            return false;
        }
    }

    LibraryProfile profile;
    profile.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    profile.name = name.trimmed();
    if (profile.name.isEmpty()) {
        profile.name = QFileInfo(normalized).fileName();
    }
    if (profile.name.isEmpty()) {
        profile.name = QStringLiteral("Library");
    }
    profile.path = normalized;
    profiles.append(profile);

    QJsonArray array;
    for (const LibraryProfile& stored : std::as_const(profiles)) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), stored.id);
        object.insert(QStringLiteral("name"), stored.name);
        object.insert(QStringLiteral("path"), stored.path);
        array.append(object);
    }
    const QDir registryDir = QFileInfo(m_registryPath).absoluteDir();
    if (!registryDir.exists() && !QDir().mkpath(registryDir.absolutePath())) {
        setError(pError, QStringLiteral("Could not create the profile registry folder."));
        return false;
    }
    QFile file(m_registryPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(pError, QStringLiteral("Could not write the profile registry."));
        return false;
    }
    file.write(QJsonDocument(array).toJson(QJsonDocument::Compact));
    return true;
}

QStringList LibraryProfileManager::restartArguments(const QStringList& arguments,
        const QString& settingsPath) {
    QStringList result;
    if (arguments.isEmpty()) {
        return result;
    }
    result.append(arguments.first());
    for (int i = 1; i < arguments.size(); ++i) {
        const QString& argument = arguments.at(i);
        if (argument == QLatin1String("--settings-path") ||
                argument == QLatin1String("--settingsPath")) {
            ++i;
            continue;
        }
        if (argument.startsWith(QLatin1String("--settings-path=")) ||
                argument.startsWith(QLatin1String("--settingsPath="))) {
            continue;
        }
        result.append(argument);
    }
    if (!settingsPath.isEmpty()) {
        result.append(QStringLiteral("--settings-path"));
        result.append(settingsPath);
    }
    return result;
}

bool LibraryProfileManager::switchProfile(const QString& settingsPath,
        QString* pError) const {
    const QString target = normalizedPath(settingsPath);
    if (!target.isEmpty() && !QFileInfo(target).isDir()) {
        setError(pError, QStringLiteral("The selected library folder does not exist."));
        return false;
    }
    const QStringList arguments = restartArguments(
            QCoreApplication::arguments(), target);
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), arguments)) {
        setError(pError, QStringLiteral("Could not restart Paramix."));
        return false;
    }
    QCoreApplication::quit();
    return true;
}
