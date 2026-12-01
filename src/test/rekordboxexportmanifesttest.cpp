#include <gtest/gtest.h>

#include <QFile>
#include <QTemporaryDir>

#include "library/export/rekordbox/rekordboxdeviceejector.h"
#include "library/export/rekordbox/rekordboxexportmanifest.h"

namespace mixxx {
namespace rekordbox {

TEST(RekordboxExportManifestTest, RoundTripsThroughJson) {
    QTemporaryDir root;
    ASSERT_TRUE(root.isValid());

    RekordboxExportManifest manifest;
    manifest.deviceName = QStringLiteral("USB STICK");
    manifest.playlistCount = 3;
    RekordboxManifestTrack track;
    track.trackId = 7;
    track.sourceLocation = QStringLiteral("/music/one.mp3");
    track.relativePath = QStringLiteral("Contents/Artist/one.mp3");
    track.size = 1234;
    track.modifiedMs = 5678;
    track.artworkPath = QStringLiteral("PIONEER/Artwork/7.jpg");
    manifest.tracks.append(track);

    QString error;
    ASSERT_TRUE(manifest.write(QDir(root.path()), &error)) << error.toStdString();
    ASSERT_TRUE(QFile::exists(
            QDir(root.path()).filePath(RekordboxExportManifest::relativePath())));

    const RekordboxExportManifest loaded =
            RekordboxExportManifest::read(QDir(root.path()));
    EXPECT_EQ(RekordboxExportManifest::kVersion, loaded.version);
    EXPECT_EQ(QStringLiteral("USB STICK"), loaded.deviceName);
    EXPECT_EQ(3, loaded.playlistCount);
    ASSERT_EQ(1, loaded.tracks.size());
    EXPECT_EQ(7u, loaded.tracks.first().trackId);
    EXPECT_EQ(QStringLiteral("/music/one.mp3"), loaded.tracks.first().sourceLocation);
    EXPECT_EQ(QStringLiteral("Contents/Artist/one.mp3"), loaded.tracks.first().relativePath);
    EXPECT_EQ(1234, loaded.tracks.first().size);
    EXPECT_EQ(5678, loaded.tracks.first().modifiedMs);
    EXPECT_EQ(QStringLiteral("PIONEER/Artwork/7.jpg"), loaded.tracks.first().artworkPath);
}

TEST(RekordboxExportManifestTest, MissingManifestIsEmpty) {
    QTemporaryDir root;
    ASSERT_TRUE(root.isValid());
    const RekordboxExportManifest manifest =
            RekordboxExportManifest::read(QDir(root.path()));
    EXPECT_TRUE(manifest.tracks.isEmpty());
    EXPECT_TRUE(manifest.findByLocation(QStringLiteral("/music/one.mp3")) == nullptr);
    EXPECT_TRUE(manifest.findByTrackId(7) == nullptr);
}

TEST(RekordboxExportManifestTest, FindsAndComparesEntries) {
    RekordboxExportManifest manifest;
    RekordboxManifestTrack track;
    track.trackId = 4;
    track.sourceLocation = QStringLiteral("/music/one.mp3");
    manifest.tracks.append(track);

    ASSERT_NE(nullptr, manifest.findByLocation(QStringLiteral("/music/one.mp3")));
    ASSERT_NE(nullptr, manifest.findByTrackId(4));
    EXPECT_EQ(nullptr, manifest.findByLocation(QStringLiteral("/music/two.mp3")));

    QTemporaryDir root;
    ASSERT_TRUE(root.isValid());
    const QString path = QDir(root.path()).filePath(QStringLiteral("one.mp3"));
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(4, file.write("abcd"));
    file.close();

    const QFileInfo info(path);
    RekordboxManifestTrack entry;
    entry.size = info.size();
    entry.modifiedMs = info.lastModified().toMSecsSinceEpoch();
    EXPECT_TRUE(RekordboxExportManifest::isUnchanged(entry, info));

    entry.size += 1;
    EXPECT_FALSE(RekordboxExportManifest::isUnchanged(entry, info));
}

TEST(RekordboxDeviceEjectorTest, RefusesPathsThatAreNotMountedDirectories) {
    QString error;
    EXPECT_FALSE(RekordboxDeviceEjector::eject(QString(), &error));
    EXPECT_FALSE(error.isEmpty());

    error.clear();
    EXPECT_FALSE(RekordboxDeviceEjector::eject(
                         QStringLiteral("/definitely/not/a/mounted/device"), &error));
    EXPECT_FALSE(error.isEmpty());
}

} // namespace rekordbox
} // namespace mixxx
