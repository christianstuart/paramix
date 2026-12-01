#pragma once

#include <QList>
#include <QString>
#include <QStringList>

struct LibraryProfile {
    QString id;
    QString name;
    QString path;
    bool current = false;
    bool isDefault = false;
};

/// Registry of Paramix settings directories, each holding a `mixxxdb.sqlite`.
///
/// A switch is always a restart: the database connection pool, library models,
/// scanner and audio engine are built around one settings directory.
class LibraryProfileManager {
  public:
    explicit LibraryProfileManager(QString registryPath = defaultRegistryPath());

    QList<LibraryProfile> profiles() const;
    bool addProfile(const QString& name, const QString& path, QString* pError = nullptr);

    /// The command line that reopens Paramix in `settingsPath`; an empty path
    /// means the platform default settings directory.
    static QStringList restartArguments(const QStringList& arguments,
            const QString& settingsPath);

    /// Starts a new process in `settingsPath` and quits this one.
    bool switchProfile(const QString& settingsPath, QString* pError = nullptr) const;

    static QString defaultRegistryPath();
    static QString defaultSettingsPath();

  private:
    QList<LibraryProfile> readStoredProfiles() const;
    const QString m_registryPath;
};
