#include "library/librarybackupmanager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QtDebug>
#include <utility>

#include "library/trackcollection.h"

namespace {

const ConfigKey kBackupDirectoryKey("[Library]", "BackupDirectory");

QString escapedSqlString(QString text) {
    text.replace(QLatin1Char('\''), QStringLiteral("''"));
    return text;
}

qint64 directorySize(const QDir& dir) {
    qint64 size = 0;
    const QFileInfoList entries = dir.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo& entry : entries) {
        if (entry.isDir()) {
            size += directorySize(QDir(entry.absoluteFilePath()));
        } else {
            size += entry.size();
        }
    }
    return size;
}

void setError(QString* pError, const QString& message) {
    if (pError != nullptr) {
        *pError = message;
    }
}

} // namespace

LibraryBackupManager::LibraryBackupManager(TrackCollection* pTrackCollection,
        UserSettingsPointer pConfig)
        : m_pTrackCollection(pTrackCollection),
          m_pConfig(std::move(pConfig)) {
}

QString LibraryBackupManager::backupDirectory() const {
    const QString fallback = QDir(m_pConfig->getSettingsPath())
                                     .filePath(QStringLiteral("backups"));
    return m_pConfig->getValue(kBackupDirectoryKey, fallback);
}

bool LibraryBackupManager::setBackupDirectory(const QString& path, QString* pError) {
    if (path.trimmed().isEmpty()) {
        setError(pError, QStringLiteral("Choose a backup folder."));
        return false;
    }
    const QString absolute = QFileInfo(path).absoluteFilePath();
    if (!QDir().mkpath(absolute)) {
        setError(pError, QStringLiteral("Could not create the backup folder."));
        return false;
    }
    m_pConfig->setValue(kBackupDirectoryKey, absolute);
    return true;
}

QString LibraryBackupManager::uniqueBackupName() const {
    const QString base = QStringLiteral("paramix-%1")
                                 .arg(QDateTime::currentDateTime().toString(
                                         QStringLiteral("yyyyMMdd-HHmmss")));
    const QDir dir(backupDirectory());
    for (int i = 0; i < 1000; ++i) {
        const QString name = i == 0
                ? base
                : QStringLiteral("%1-%2").arg(base).arg(i);
        if (!dir.exists(name)) {
            return name;
        }
    }
    return base;
}

QString LibraryBackupManager::createBackup(QString* pError) {
    const QString root = backupDirectory();
    if (!QDir().mkpath(root)) {
        setError(pError, QStringLiteral("Could not create the backup folder."));
        return QString();
    }
    const QString name = uniqueBackupName();
    const QDir backup(QDir(root).filePath(name));
    if (!QDir().mkpath(backup.absolutePath())) {
        setError(pError, QStringLiteral("Could not create the backup."));
        return QString();
    }

    const QString databasePath = backup.filePath(QStringLiteral("mixxxdb.sqlite"));
    QSqlQuery query(m_pTrackCollection->database());
    if (!query.exec(QStringLiteral("VACUUM INTO '%1'")
                            .arg(escapedSqlString(databasePath)))) {
        setError(pError, QStringLiteral("Could not copy the library database: %1")
                                 .arg(query.lastError().text()));
        QDir(backup.absolutePath()).removeRecursively();
        return QString();
    }

    const QDir settings(m_pConfig->getSettingsPath());
    for (const QString& file : {QStringLiteral("mixxx.cfg"),
                 QStringLiteral("soundconfig.xml")}) {
        const QString source = settings.filePath(file);
        if (QFileInfo::exists(source)) {
            QFile::copy(source, backup.filePath(file));
        }
    }
    return name;
}

QList<LibraryBackup> LibraryBackupManager::listBackups() const {
    QList<LibraryBackup> backups;
    QDir root(backupDirectory());
    if (!root.exists()) {
        return backups;
    }
    const QFileInfoList entries = root.entryInfoList(
            {QStringLiteral("paramix-*")},
            QDir::Dirs | QDir::NoDotAndDotDot,
            QDir::Time);
    for (const QFileInfo& entry : entries) {
        if (!QFileInfo::exists(
                    QDir(entry.absoluteFilePath()).filePath(
                            QStringLiteral("mixxxdb.sqlite")))) {
            continue;
        }
        LibraryBackup backup;
        backup.name = entry.fileName();
        backup.path = entry.absoluteFilePath();
        backup.sizeBytes = directorySize(QDir(entry.absoluteFilePath()));
        backup.created = entry.lastModified().toString(Qt::ISODate);
        backups.append(backup);
    }
    return backups;
}

bool LibraryBackupManager::validBackupName(const QString& name) const {
    return name.startsWith(QStringLiteral("paramix-")) &&
            !name.contains(QLatin1Char('/')) &&
            !name.contains(QLatin1Char('\\')) &&
            !name.contains(QStringLiteral(".."));
}

bool LibraryBackupManager::deleteBackup(const QString& name, QString* pError) {
    if (!validBackupName(name)) {
        setError(pError, QStringLiteral("Invalid backup name."));
        return false;
    }
    QDir backup(QDir(backupDirectory()).filePath(name));
    if (!backup.exists()) {
        setError(pError, QStringLiteral("The backup no longer exists."));
        return false;
    }
    if (!backup.removeRecursively()) {
        setError(pError, QStringLiteral("Could not delete the backup."));
        return false;
    }
    return true;
}

QString LibraryBackupManager::pendingRestorePath(const QString& settingsPath) {
    return QDir(settingsPath).filePath(QStringLiteral("mixxxdb.sqlite.restore"));
}

bool LibraryBackupManager::restoreBackup(const QString& name, QString* pError) {
    if (!validBackupName(name)) {
        setError(pError, QStringLiteral("Invalid backup name."));
        return false;
    }
    const QString source = QDir(QDir(backupDirectory()).filePath(name))
                                   .filePath(QStringLiteral("mixxxdb.sqlite"));
    if (!QFileInfo::exists(source)) {
        setError(pError, QStringLiteral("The backup database is missing."));
        return false;
    }
    const QString pending = pendingRestorePath(m_pConfig->getSettingsPath());
    QFile::remove(pending);
    if (!QFile::copy(source, pending)) {
        setError(pError, QStringLiteral("Could not stage the restore."));
        return false;
    }
    return true;
}
