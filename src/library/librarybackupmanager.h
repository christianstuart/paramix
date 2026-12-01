#pragma once

#include <QList>
#include <QString>

#include "preferences/usersettings.h"

class TrackCollection;

struct LibraryBackup {
    QString name;
    QString path;
    qint64 sizeBytes = 0;
    QString created;
};

/// Creates and manages library backups.
///
/// A backup holds the SQLite database and the user's main config files. Stems
/// are deliberately excluded by default. Restore writes a pending database
/// file; the next launch swaps it in before opening the library.
class LibraryBackupManager {
  public:
    LibraryBackupManager(TrackCollection* pTrackCollection,
            UserSettingsPointer pConfig);

    QString backupDirectory() const;
    bool setBackupDirectory(const QString& path, QString* pError = nullptr);

    QString createBackup(QString* pError = nullptr);
    QList<LibraryBackup> listBackups() const;
    bool deleteBackup(const QString& name, QString* pError = nullptr);

    /// Writes the backup's database to `mixxxdb.sqlite.restore` and returns
    /// true. The next launch applies it.
    bool restoreBackup(const QString& name, QString* pError = nullptr);

    static QString pendingRestorePath(const QString& settingsPath);

  private:
    QString uniqueBackupName() const;
    bool validBackupName(const QString& name) const;

    TrackCollection* const m_pTrackCollection;
    const UserSettingsPointer m_pConfig;
};
