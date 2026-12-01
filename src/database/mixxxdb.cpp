#include "database/mixxxdb.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlQuery>
#include <QUrl>
#include <QVariant>

#include "database/schemamanager.h"
#include "moc_mixxxdb.cpp"
#include "util/assert.h"
#include "util/logger.h"

// The schema XML is baked into the binary via Qt resources.
// static
const QString MixxxDb::kDefaultSchemaFile(":/schema.xml");

// static
const int MixxxDb::kRequiredSchemaVersion = 46;

namespace {

const mixxx::Logger kLogger("MixxxDb");

const QString kType = QStringLiteral("QSQLITE");

const QString kConnectOptions = QStringLiteral("QSQLITE_OPEN_URI");

const QString kUriPrefix = QStringLiteral("file://");

const QString kDefaultFileName = QStringLiteral("mixxxdb.sqlite");

const QString kUserName = QStringLiteral("mixxx");

const QString kPassword = QStringLiteral("mixxx");

// The connection parameters for the main Mixxx DB
mixxx::DbConnection::Params dbConnectionParams(
        const UserSettingsPointer& pConfig,
        bool inMemoryConnection) {
    mixxx::DbConnection::Params params;
    params.type = kType;
    params.connectOptions = kConnectOptions;
    params.filePath = kUriPrefix;
    const QString absFilePath =
            QDir(pConfig->getSettingsPath()).absoluteFilePath(kDefaultFileName);
    // On Windows absFilePath starts with a drive letter instead of
    // the leading '/' as required.
    // https://www.sqlite.org/c3ref/open.html#urifilenameexamples
    if (!absFilePath.startsWith(QChar('/'))) {
        params.filePath += QChar('/');
    }
    params.filePath += absFilePath;
    // Allow multiple connections to the same in-memory database by
    // using a named connection. This is needed to make the database
    // connection pool work correctly even during tests.
    //
    // See also:
    // https://www.sqlite.org/inmemorydb.html
    if (inMemoryConnection) {
        params.filePath += QStringLiteral("?mode=memory&cache=shared");
    }
    params.userName = kUserName;
    params.password = kPassword;
    return params;
}

} // anonymous namespace

MixxxDb::MixxxDb(
        const UserSettingsPointer& pConfig,
        bool inMemoryConnection)
        : m_pDbConnectionPool(std::make_shared<mixxx::DbConnectionPool>(dbConnectionParams(pConfig, inMemoryConnection), "MIXXX")) {
}

namespace {

/// Keeps a copy of the database before an upgrade changes it. A failed copy
/// is logged but does not block the upgrade: existing installs must still be
/// able to open their library.
void backupBeforeSchemaUpgrade(const QSqlDatabase& database,
        int currentVersion,
        int targetVersion) {
    QString path = database.databaseName();
    if (path.isEmpty() || path.contains(QStringLiteral(":memory:"))) {
        return;
    }
    if (path.startsWith(QStringLiteral("file://"))) {
        path = QUrl(path).toLocalFile();
    }
    const QFileInfo databaseFile(path);
    if (!databaseFile.exists() || !databaseFile.isFile()) {
        return;
    }
    const QString backupPath = databaseFile.absolutePath() +
            QStringLiteral("/mixxxdb.v%1.pre-v%2.sqlite")
                    .arg(QString::number(currentVersion),
                            QString::number(targetVersion));
    if (QFileInfo::exists(backupPath)) {
        return;
    }
    if (QFile::copy(databaseFile.absoluteFilePath(), backupPath)) {
        kLogger.info() << "Backed up the library database before upgrading from"
                       << currentVersion << "to" << targetVersion << "at"
                       << backupPath;
    } else {
        kLogger.warning() << "Could not back up the library database before"
                          << "upgrading from" << currentVersion << "to"
                          << targetVersion;
    }
}

} // namespace

void MixxxDb::applyPendingRestore(const QString& settingsPath) {
    const QDir dir(settingsPath);
    const QString pending = dir.filePath(QStringLiteral("mixxxdb.sqlite.restore"));
    if (!QFileInfo::exists(pending)) {
        return;
    }
    const QString database = dir.filePath(QStringLiteral("mixxxdb.sqlite"));
    if (QFileInfo::exists(database)) {
        const QString backup = database + QStringLiteral(".before-restore-") +
                QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
        if (!QFile::rename(database, backup)) {
            kLogger.warning() << "Could not set aside the current library before restore";
            return;
        }
    }
    QFile::remove(database + QStringLiteral("-wal"));
    QFile::remove(database + QStringLiteral("-shm"));
    if (QFile::rename(pending, database)) {
        kLogger.info() << "Applied the pending library restore";
    } else {
        kLogger.warning() << "Could not apply the pending library restore";
    }
}

bool MixxxDb::initDatabaseSchema(
        const QSqlDatabase& database,
        int schemaVersion,
        const QString& schemaFile) {
    const int currentVersion = SchemaManager(database).readCurrentVersion();
    if (currentVersion > 0 && currentVersion < schemaVersion) {
        backupBeforeSchemaUpgrade(database, currentVersion, schemaVersion);
    }

    QString okToExit = tr("Click OK to exit.");
    QString upgradeFailed = tr("Cannot upgrade database schema");
    QString upgradeToVersionFailed =
            tr("Unable to upgrade your database schema to version %1")
                    .arg(QString::number(schemaVersion));
    QString helpContact = tr("For help with database issues consult:") + "\n" +
            "https://github.com/christianstuart/paramix/issues";

    switch (SchemaManager(database).upgradeToSchemaVersion(schemaVersion, schemaFile)) {
    case SchemaManager::Result::CurrentVersion:
    case SchemaManager::Result::UpgradeSucceeded:
    case SchemaManager::Result::NewerVersionBackwardsCompatible:
        return true; // done
    case SchemaManager::Result::UpgradeFailed:
        QMessageBox::warning(nullptr,
                upgradeFailed,
                upgradeToVersionFailed + "\n" +
                        tr("Your mixxxdb.sqlite file may be corrupt.") +
                        "\n" + tr("Try renaming it and restarting Paramix.") +
                        "\n" + helpContact + "\n\n" + okToExit,
                QMessageBox::Ok);
        return false; // abort
    case SchemaManager::Result::NewerVersionIncompatible:
        QMessageBox::warning(nullptr,
                upgradeFailed,
                upgradeToVersionFailed + "\n" +
                        tr("Your mixxxdb.sqlite file was created by a newer "
                           "version of Paramix and is incompatible.") +
                        "\n\n" + okToExit,
                QMessageBox::Ok);
        return false; // abort
    case SchemaManager::Result::SchemaError:
        QMessageBox::warning(nullptr,
                upgradeFailed,
                upgradeToVersionFailed + "\n" +
                        tr("The database schema file is invalid.") + "\n" +
                        helpContact + "\n\n" + okToExit,
                QMessageBox::Ok);
        return false; // abort
    }
    // Suppress compiler warning
    DEBUG_ASSERT(!"unhandled switch/case");
    return false;
}
