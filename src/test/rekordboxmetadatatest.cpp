#include <gtest/gtest.h>

#include <QDate>
#include <QDateTime>
#include <QTime>

#include "library/dao/trackdao.h"
#include "library/trackcollectionmanager.h"
#include "test/librarytest.h"
#include "track/track.h"

namespace mixxx {
namespace rekordbox {

class RekordboxMetadataTest : public LibraryTest {};

TEST_F(RekordboxMetadataTest, PersistsEveryField) {
    auto pTrack = getOrAddTrackByLocation(
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav")));
    ASSERT_TRUE(pTrack);

    pTrack->setLabel(QStringLiteral("Hospital"));
    pTrack->setOriginalArtist(QStringLiteral("Original"));
    pTrack->setRemixer(QStringLiteral("Remixer"));
    pTrack->setLyricist(QStringLiteral("Lyricist"));
    pTrack->setMixName(QStringLiteral("Extended Mix"));
    pTrack->setDiscNumber(QStringLiteral("2"));
    pTrack->setReleaseDate(QStringLiteral("2024-05-01"));
    pTrack->setMessage(QStringLiteral("Peak time"));
    pTrack->setPublish(true);
    pTrack->setHotcueAutoload(false);
    const QDateTime fileCreated(QDate(2020, 1, 2), QTime(3, 4, 5), Qt::UTC);
    pTrack->setFileCreated(fileCreated);

    ASSERT_EQ(TrackCollectionManager::SaveTrackResult::Saved,
            trackCollectionManager()->saveTrack(pTrack));
    const TrackId trackId = pTrack->getId();

    // Drop the last reference so the next lookup reloads from the database.
    pTrack.reset();
    const auto pReloaded = trackCollectionManager()->getTrackById(trackId);
    ASSERT_TRUE(pReloaded);

    EXPECT_EQ(QStringLiteral("Hospital"), pReloaded->getLabel());
    EXPECT_EQ(QStringLiteral("Original"), pReloaded->getOriginalArtist());
    EXPECT_EQ(QStringLiteral("Remixer"), pReloaded->getRemixer());
    EXPECT_EQ(QStringLiteral("Lyricist"), pReloaded->getLyricist());
    EXPECT_EQ(QStringLiteral("Extended Mix"), pReloaded->getMixName());
    EXPECT_EQ(QStringLiteral("2"), pReloaded->getDiscNumber());
    EXPECT_EQ(QStringLiteral("2024-05-01"), pReloaded->getReleaseDate());
    EXPECT_EQ(QStringLiteral("Peak time"), pReloaded->getMessage());
    EXPECT_TRUE(pReloaded->getPublish());
    EXPECT_FALSE(pReloaded->getHotcueAutoload());
    ASSERT_TRUE(pReloaded->getFileCreated().isValid());
    EXPECT_EQ(fileCreated.toSecsSinceEpoch(),
            pReloaded->getFileCreated().toSecsSinceEpoch());
}

TEST_F(RekordboxMetadataTest, DefaultsAreEmptyAndAutoloadIsOn) {
    const auto pTrack = getOrAddTrackByLocation(
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav")));
    ASSERT_TRUE(pTrack);

    EXPECT_TRUE(pTrack->getLabel().isEmpty());
    EXPECT_TRUE(pTrack->getOriginalArtist().isEmpty());
    EXPECT_TRUE(pTrack->getRemixer().isEmpty());
    EXPECT_TRUE(pTrack->getLyricist().isEmpty());
    EXPECT_TRUE(pTrack->getMixName().isEmpty());
    EXPECT_TRUE(pTrack->getDiscNumber().isEmpty());
    EXPECT_TRUE(pTrack->getReleaseDate().isEmpty());
    EXPECT_TRUE(pTrack->getMessage().isEmpty());
    EXPECT_FALSE(pTrack->getPublish());
    EXPECT_TRUE(pTrack->getHotcueAutoload());
}

} // namespace rekordbox
} // namespace mixxx
