#pragma once

#include "preferences/usersettings.h"
#include "util/db/dbconnectionpool.h"

class QSqlDatabase;

class MixxxDb : public QObject {
    Q_OBJECT

  public:
    static const QString kDefaultSchemaFile;

    static const int kRequiredSchemaVersion;

    static bool initDatabaseSchema(
            const QSqlDatabase& database,
            int schemaVersion = kRequiredSchemaVersion,
            const QString& schemaFile = kDefaultSchemaFile);

    /// Applies a database staged as `mixxxdb.sqlite.restore` before the pool
    /// opens. Must be called while no connection to the library is open.
    static void applyPendingRestore(const QString& settingsPath);

    explicit MixxxDb(
            const UserSettingsPointer& pConfig,
            bool inMemoryConnection = false);

    mixxx::DbConnectionPoolPtr connectionPool() const {
        return m_pDbConnectionPool;
    }

  private:
    mixxx::DbConnectionPoolPtr m_pDbConnectionPool;
};
