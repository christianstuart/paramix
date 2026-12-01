#include <gtest/gtest.h>

#include <QDir>
#include <QFile>
#include <QSet>
#include <QSqlQuery>
#include <QTemporaryDir>

#include "library/libraryrelocator.h"
#include "test/librarytest.h"
#include "track/track.h"

class LibraryRelocatorTest : public LibraryTest {};

TEST_F(LibraryRelocatorTest, RelocatesOneTrackAndClearsMissingState) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString source =
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav"));
    ASSERT_TRUE(QFile::exists(source)) << source.toStdString();
    const QString original = dir.filePath(QStringLiteral("original.wav"));
    const QString moved = dir.filePath(QStringLiteral("moved.wav"));
    ASSERT_TRUE(QFile::copy(source, original));

    const TrackPointer pTrack = getOrAddTrackByLocation(original);
    ASSERT_TRUE(pTrack);
    const TrackId trackId = pTrack->getId();

    ASSERT_TRUE(QFile::rename(original, moved));
    LibraryRelocator relocator(internalCollection());
    QString error;
    ASSERT_TRUE(relocator.relocate(trackId, moved, &error)) << error.toStdString();
    EXPECT_EQ(moved, relocator.trackLocation(trackId));

    QSqlQuery query(internalCollection()->database());
    query.prepare(QStringLiteral(
            "SELECT fs_deleted, needs_verification FROM track_locations "
            "JOIN library ON library.location = track_locations.id "
            "WHERE library.id = :id"));
    query.bindValue(QStringLiteral(":id"), trackId.toVariant());
    ASSERT_TRUE(query.exec());
    ASSERT_TRUE(query.next());
    EXPECT_EQ(0, query.value(0).toInt());
    EXPECT_EQ(0, query.value(1).toInt());
}

TEST_F(LibraryRelocatorTest, RefusesAFileAlreadyHeldByAnotherTrack) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString source =
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav"));
    ASSERT_TRUE(QFile::exists(source));
    const QString first = dir.filePath(QStringLiteral("first.wav"));
    const QString second = dir.filePath(QStringLiteral("second.wav"));
    ASSERT_TRUE(QFile::copy(source, first));
    ASSERT_TRUE(QFile::copy(source, second));

    const TrackPointer firstTrack = getOrAddTrackByLocation(first);
    const TrackPointer secondTrack = getOrAddTrackByLocation(second);
    ASSERT_TRUE(firstTrack);
    ASSERT_TRUE(secondTrack);

    LibraryRelocator relocator(internalCollection());
    QString error;
    EXPECT_FALSE(relocator.relocate(firstTrack->getId(), second, &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST_F(LibraryRelocatorTest, AutoRelocateFindsTheFileByItsFileName) {
    QTemporaryDir dir;
    QTemporaryDir searchRoot;
    ASSERT_TRUE(dir.isValid());
    ASSERT_TRUE(searchRoot.isValid());
    const QString source =
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav"));
    ASSERT_TRUE(QFile::exists(source));

    const QString original = dir.filePath(QStringLiteral("auto.wav"));
    ASSERT_TRUE(QFile::copy(source, original));
    const TrackPointer pTrack = getOrAddTrackByLocation(original);
    ASSERT_TRUE(pTrack);
    ASSERT_TRUE(QFile::remove(original));

    const QString found = searchRoot.filePath(QStringLiteral("found/auto.wav"));
    ASSERT_TRUE(QDir(searchRoot.path()).mkpath(QStringLiteral("found")));
    ASSERT_TRUE(QFile::copy(source, found));

    LibraryRelocator relocator(internalCollection());
    QSet<TrackId> missed;
    QString error;
    const int relocated = relocator.autoRelocate(
            {pTrack->getId()}, {searchRoot.path()}, &missed, &error);
    EXPECT_EQ(1, relocated) << error.toStdString();
    EXPECT_TRUE(missed.isEmpty());
    EXPECT_EQ(found, relocator.trackLocation(pTrack->getId()));
}

TEST_F(LibraryRelocatorTest, RelocateByLocationAppliesThePrefix) {
    QTemporaryDir dir;
    ASSERT_TRUE(dir.isValid());
    const QString source =
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav"));
    ASSERT_TRUE(QFile::exists(source));
    const QString oldPath = dir.filePath(QStringLiteral("old/track.wav"));
    ASSERT_TRUE(QDir(dir.path()).mkpath(QStringLiteral("old")));
    ASSERT_TRUE(QFile::copy(source, oldPath));
    const TrackPointer pTrack = getOrAddTrackByLocation(oldPath);
    ASSERT_TRUE(pTrack);

    const QString newPath = dir.filePath(QStringLiteral("new/track.wav"));
    ASSERT_TRUE(QDir(dir.path()).mkpath(QStringLiteral("new")));
    ASSERT_TRUE(QFile::copy(source, newPath));
    ASSERT_TRUE(QFile::remove(oldPath));

    LibraryRelocator relocator(internalCollection());
    QString error;
    EXPECT_EQ(1, relocator.relocateByLocation({pTrack->getId()},
                          dir.filePath(QStringLiteral("old/")),
                          dir.filePath(QStringLiteral("new/")),
                          &error))
            << error.toStdString();
    EXPECT_EQ(newPath, relocator.trackLocation(pTrack->getId()));
}
