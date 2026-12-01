#include <gtest/gtest.h>

#include <QDir>
#include <QTemporaryDir>

#include "library/libraryprofiles.h"

TEST(LibraryProfileManagerTest, AddsAndListsProfiles) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString registry = dir.filePath(QStringLiteral("profiles.json"));
    LibraryProfileManager manager(registry);

    const QList<LibraryProfile> initial = manager.profiles();
    ASSERT_FALSE(initial.isEmpty());
    EXPECT_TRUE(initial.first().isDefault);

    const QString path = dir.filePath(QStringLiteral("library-one"));
    QString error;
    ASSERT_TRUE(manager.addProfile(QStringLiteral("Library One"), path, &error))
            << error.toStdString();

    const QList<LibraryProfile> profiles = manager.profiles();
    bool found = false;
    for (const LibraryProfile& profile : profiles) {
        if (profile.name == QStringLiteral("Library One")) {
            found = true;
            EXPECT_FALSE(profile.isDefault);
            EXPECT_TRUE(profile.path.startsWith(QDir(dir.path()).absolutePath()));
        }
    }
    EXPECT_TRUE(found);

    EXPECT_FALSE(manager.addProfile(QStringLiteral("Duplicate"), path, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(LibraryProfileManagerTest, RestartArgumentsReplaceTheSettingsPath) {
    const QStringList original{
            QStringLiteral("Paramix"),
            QStringLiteral("--developer"),
            QStringLiteral("--settings-path"),
            QStringLiteral("/old/library"),
            QStringLiteral("--foo")};
    const QStringList replaced = LibraryProfileManager::restartArguments(
            original, QStringLiteral("/new/library"));
    ASSERT_EQ(5, replaced.size());
    EXPECT_EQ(QStringLiteral("Paramix"), replaced.at(0));
    EXPECT_EQ(QStringLiteral("--developer"), replaced.at(1));
    EXPECT_EQ(QStringLiteral("--foo"), replaced.at(2));
    EXPECT_EQ(QStringLiteral("--settings-path"), replaced.at(3));
    EXPECT_EQ(QStringLiteral("/new/library"), replaced.at(4));

    const QStringList defaultProfile = LibraryProfileManager::restartArguments(
            original, QString());
    EXPECT_FALSE(defaultProfile.contains(QStringLiteral("--settings-path")));
    EXPECT_FALSE(defaultProfile.contains(QStringLiteral("/old/library")));
    EXPECT_TRUE(defaultProfile.contains(QStringLiteral("--foo")));
}

TEST(LibraryProfileManagerTest, RestartArgumentsKeepTheProgram) {
    const QStringList original{
            QStringLiteral("Paramix"),
            QStringLiteral("--settingsPath=/old"),
            QStringLiteral("--foo")};
    const QStringList replaced = LibraryProfileManager::restartArguments(
            original, QStringLiteral("/new"));
    EXPECT_EQ(QStringLiteral("Paramix"), replaced.first());
    EXPECT_TRUE(replaced.contains(QStringLiteral("--foo")));
    EXPECT_TRUE(replaced.contains(QStringLiteral("/new")));
    EXPECT_FALSE(replaced.contains(QStringLiteral("--settingsPath=/old")));
}
