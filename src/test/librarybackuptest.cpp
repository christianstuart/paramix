#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "library/librarybackupmanager.h"
#include "test/librarytest.h"

class LibraryBackupManagerTest : public LibraryTest {};

TEST_F(LibraryBackupManagerTest, CreatesListsAndDeletesABackup) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    LibraryBackupManager manager(internalCollection(), config());
    QString error;
    ASSERT_TRUE(manager.setBackupDirectory(dir.path(), &error)) << error.toStdString();

    const QString name = manager.createBackup(&error);
    ASSERT_FALSE(name.isEmpty()) << error.toStdString();
    const QList<LibraryBackup> backups = manager.listBackups();
    ASSERT_EQ(1, backups.size());
    EXPECT_EQ(name, backups.first().name);
    EXPECT_TRUE(QFileInfo::exists(
            QDir(backups.first().path).filePath(QStringLiteral("mixxxdb.sqlite"))));
    EXPECT_GT(backups.first().sizeBytes, 0);

    ASSERT_TRUE(manager.deleteBackup(name, &error)) << error.toStdString();
    EXPECT_TRUE(manager.listBackups().isEmpty());
}

TEST_F(LibraryBackupManagerTest, RestoreStagesTheDatabaseForNextLaunch) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    LibraryBackupManager manager(internalCollection(), config());
    QString error;
    ASSERT_TRUE(manager.setBackupDirectory(dir.path(), &error));

    const QString name = manager.createBackup(&error);
    ASSERT_FALSE(name.isEmpty()) << error.toStdString();
    const QString pending = LibraryBackupManager::pendingRestorePath(
            config()->getSettingsPath());
    QFile::remove(pending);

    ASSERT_TRUE(manager.restoreBackup(name, &error)) << error.toStdString();
    EXPECT_TRUE(QFileInfo::exists(pending));
    QFile::remove(pending);
}
