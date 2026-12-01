#include <gtest/gtest.h>

#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QXmlStreamReader>

#include "library/dao/playlistdao.h"
#include "library/dao/playlistfolderdao.h"
#include "library/export/rekordbox/rekordboxxmlexporter.h"
#include "library/export/rekordbox/rekordboxxmlimporter.h"
#include "test/librarytest.h"
#include "track/cue.h"
#include "track/track.h"

namespace mixxx {
namespace rekordbox {

namespace {

/// rekordbox writes `file://localhost`; the importer must read both forms.
QString xmlFileUrl(const QString& path) {
    QString url = QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
    if (url.startsWith(QStringLiteral("file:///"))) {
        url.replace(0, 7, QStringLiteral("file://localhost"));
    }
    return url;
}

QString makeDocument(const QString& collectionTracks,
        const QString& playlists,
        int collectionEntries) {
    return QStringLiteral(
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<DJ_PLAYLISTS Version=\"1.0.0\">\n"
            "  <PRODUCT Name=\"rekordbox\" Version=\"6.8.0\" Company=\"Pioneer DJ\"/>\n"
            "  <COLLECTION Entries=\"%1\">\n"
            "%2\n"
            "  </COLLECTION>\n"
            "  <PLAYLISTS>\n"
            "%3\n"
            "  </PLAYLISTS>\n"
            "</DJ_PLAYLISTS>\n")
            .arg(collectionEntries)
            .arg(collectionTracks, playlists);
}

} // namespace

class RekordboxXmlExporterTest : public LibraryTest {};

TEST_F(RekordboxXmlExporterTest, ExportsCollectionAndPlaylistsAsXml) {
    const auto pTrack = getOrAddTrackByLocation(
            getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav")));
    ASSERT_TRUE(pTrack);

    PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
    const int playlistId = playlistDao.createPlaylist(QStringLiteral("XML Set"));
    ASSERT_GE(playlistId, 0);
    ASSERT_TRUE(playlistDao.appendTrackToPlaylist(pTrack->getId(), playlistId));

    RekordboxXmlExporter exporter(trackCollectionManager());
    const QString xml = exporter.exportToString();
    ASSERT_FALSE(xml.isEmpty());

    QXmlStreamReader reader(xml);
    bool sawPlaylist = false;
    bool sawTrack = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        if (reader.name() == QLatin1String("TRACK")) {
            sawTrack = true;
        }
        if (reader.name() == QLatin1String("NODE")) {
            if (reader.attributes().value(QStringLiteral("Name")) ==
                    QLatin1String("XML Set")) {
                sawPlaylist = true;
            }
        }
    }
    EXPECT_FALSE(reader.hasError());
    EXPECT_TRUE(sawTrack);
    EXPECT_TRUE(sawPlaylist);
}

class RekordboxXmlImporterTest : public LibraryTest {
  protected:
    QString trackLocation() const {
        return getTestDir().filePath(QStringLiteral("fixtures/beatgrid_128bpm.wav"));
    }
};

TEST_F(RekordboxXmlImporterTest, ImportsFolderTreeAndPlaylistMembership) {
    const auto pTrack = getOrAddTrackByLocation(trackLocation());
    ASSERT_TRUE(pTrack);

    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"42\" Name=\"Fixture\" Artist=\"Artist\" "
            "Location=\"%1\"/>")
                                       .arg(xmlFileUrl(trackLocation()));
    const QString playlists = QStringLiteral(
            "    <NODE Type=\"0\" Name=\"ROOT\" Count=\"1\">\n"
            "      <NODE Type=\"0\" Name=\"Sets\" Count=\"1\">\n"
            "        <NODE Type=\"1\" Name=\"Warm up\" KeyType=\"0\" Entries=\"1\">\n"
            "          <TRACK Key=\"42\"/>\n"
            "        </NODE>\n"
            "      </NODE>\n"
            "    </NODE>");

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result =
            importer.importFromString(makeDocument(collection, playlists, 1));

    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(1, result.tracksReused);
    EXPECT_EQ(0, result.tracksAdded);
    EXPECT_EQ(1, result.foldersCreated);
    EXPECT_EQ(1, result.playlistsCreated);

    PlaylistFolderDao& folderDao = internalCollection()->getPlaylistFolderDAO();
    const QList<PlaylistFolder> rootFolders = folderDao.foldersInParent(kInvalidPlaylistId);
    ASSERT_EQ(1, rootFolders.size());
    EXPECT_EQ(QStringLiteral("Sets"), rootFolders.first().name);

    PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
    const QList<int> playlistIds = playlistDao.getPlaylistIdsInFolder(rootFolders.first().id);
    ASSERT_EQ(1, playlistIds.size());
    EXPECT_EQ(QStringLiteral("Warm up"), playlistDao.getPlaylistName(playlistIds.first()));

    const QList<TrackId> members =
            playlistDao.getTrackIdsInPlaylistOrder(playlistIds.first());
    ASSERT_EQ(1, members.size());
    EXPECT_EQ(pTrack->getId(), members.first());
}

TEST_F(RekordboxXmlImporterTest, ReimportReplacesSameNamedTreeNodes) {
    const auto pTrack = getOrAddTrackByLocation(trackLocation());
    ASSERT_TRUE(pTrack);

    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"1\" Name=\"Fixture\" Location=\"%1\"/>")
                                       .arg(xmlFileUrl(trackLocation()));
    const QString playlists = QStringLiteral(
            "    <NODE Type=\"0\" Name=\"ROOT\" Count=\"1\">\n"
            "      <NODE Type=\"0\" Name=\"Sets\" Count=\"1\">\n"
            "        <NODE Type=\"1\" Name=\"Warm up\" Entries=\"1\">\n"
            "          <TRACK Key=\"1\"/>\n"
            "        </NODE>\n"
            "      </NODE>\n"
            "    </NODE>");
    const QString xml = makeDocument(collection, playlists, 1);

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult first = importer.importFromString(xml);
    ASSERT_TRUE(first.success) << first.error.toStdString();
    EXPECT_EQ(1, first.foldersCreated);
    EXPECT_EQ(1, first.playlistsCreated);

    const RekordboxXmlImportResult second = importer.importFromString(xml);
    ASSERT_TRUE(second.success) << second.error.toStdString();
    EXPECT_EQ(0, second.foldersCreated);
    EXPECT_EQ(0, second.playlistsCreated);
    EXPECT_EQ(1, second.playlistsReplaced);

    PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
    EXPECT_EQ(1, playlistDao.getPlaylists(PlaylistDAO::PLHT_NOT_HIDDEN).size());
    EXPECT_EQ(1, internalCollection()->getPlaylistFolderDAO().allFolders().size());
}

TEST_F(RekordboxXmlImporterTest, ImportsCuesAndMetadataForNewTracks) {
    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"7\" Name=\"Imported Title\" Artist=\"Imported Artist\" "
            "Rating=\"255\" AverageBpm=\"128.00\" Tonality=\"8A\" "
            "Comments=\"peak time\" Location=\"%1\">\n"
            "      <POSITION_MARK Name=\"Memory\" Type=\"0\" Start=\"0.500\" Num=\"-1\"/>\n"
            "      <POSITION_MARK Name=\"A\" Type=\"0\" Start=\"1.000\" Num=\"0\"/>\n"
            "      <POSITION_MARK Name=\"Loop\" Type=\"4\" Start=\"2.000\" End=\"3.000\" "
            "Num=\"1\"/>\n"
            "    </TRACK>")
                                       .arg(xmlFileUrl(trackLocation()));
    const QString playlists = QStringLiteral(
            "    <NODE Type=\"0\" Name=\"ROOT\" Count=\"1\">\n"
            "      <NODE Type=\"1\" Name=\"Imported\" Entries=\"1\">\n"
            "        <TRACK Key=\"7\"/>\n"
            "      </NODE>\n"
            "    </NODE>");

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result =
            importer.importFromString(makeDocument(collection, playlists, 1));

    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(1, result.tracksAdded);
    EXPECT_EQ(0, result.tracksReused);
    EXPECT_EQ(3, result.cuesImported);

    const auto pTrack = getOrAddTrackByLocation(trackLocation());
    ASSERT_TRUE(pTrack);
    EXPECT_EQ(QStringLiteral("Imported Title"), pTrack->getTitle());
    EXPECT_EQ(QStringLiteral("Imported Artist"), pTrack->getArtist());
    EXPECT_EQ(5, pTrack->getRating());
    EXPECT_EQ(QStringLiteral("peak time"), pTrack->getComment());

    const QList<CuePointer> cues = pTrack->getCuePoints();
    EXPECT_EQ(3, cues.size());
    const CuePointer pMainCue = pTrack->findCueByType(mixxx::CueType::MainCue);
    ASSERT_TRUE(pMainCue);
    const CuePointer pHotCue = pTrack->findHotcueByIndex(0);
    ASSERT_TRUE(pHotCue);
    EXPECT_EQ(mixxx::CueType::HotCue, pHotCue->getType());
    const CuePointer pLoop = pTrack->findHotcueByIndex(1);
    ASSERT_TRUE(pLoop);
    EXPECT_EQ(mixxx::CueType::Loop, pLoop->getType());
    EXPECT_GT(pLoop->getLengthFrames(), 0.0);
}

TEST_F(RekordboxXmlImporterTest, SkipsFilesThatAreNotOnDisk) {
    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"1\" Name=\"Gone\" "
            "Location=\"file://localhost/does/not/exist/gone.mp3\"/>");
    const QString playlists = QStringLiteral(
            "    <NODE Type=\"0\" Name=\"ROOT\" Count=\"1\">\n"
            "      <NODE Type=\"1\" Name=\"Empty\" Entries=\"1\">\n"
            "        <TRACK Key=\"1\"/>\n"
            "      </NODE>\n"
            "    </NODE>");

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result =
            importer.importFromString(makeDocument(collection, playlists, 1));

    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(0, result.tracksAdded);
    EXPECT_EQ(1, result.tracksSkipped);
    ASSERT_EQ(1, result.skippedTracks.size());

    PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
    const int playlistId = playlistDao.getPlaylistIdFromName(QStringLiteral("Empty"));
    ASSERT_GE(playlistId, 0);
    EXPECT_TRUE(playlistDao.getTrackIdsInPlaylistOrder(playlistId).isEmpty());
}

TEST_F(RekordboxXmlImporterTest, DoesNotAddTracksWhenDisabled) {
    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"1\" Name=\"Fixture\" Location=\"%1\"/>")
                                       .arg(xmlFileUrl(trackLocation()));

    RekordboxXmlImportOptions options;
    options.addMissingTracks = false;

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result = importer.importFromString(
            makeDocument(collection, QString(), 1), options);

    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(0, result.tracksAdded);
    EXPECT_EQ(1, result.tracksSkipped);
    EXPECT_EQ(0, trackCollectionManager()->internalCollection()
                         ->getTrackDAO()
                         .getAllTrackLocations()
                         .size());
}

TEST_F(RekordboxXmlImporterTest, RejectsDocumentsThatAreNotRekordbox) {
    RekordboxXmlImporter importer(trackCollectionManager());

    const RekordboxXmlImportResult notRekordbox =
            importer.importFromString(QStringLiteral("<PLAYLIST/>"));
    EXPECT_FALSE(notRekordbox.success);
    EXPECT_FALSE(notRekordbox.error.isEmpty());

    const RekordboxXmlImportResult broken = importer.importFromString(
            QStringLiteral("<DJ_PLAYLISTS><COLLECTION>"));
    EXPECT_FALSE(broken.success);
    EXPECT_FALSE(broken.error.isEmpty());
}

TEST_F(RekordboxXmlImporterTest, RoundTripsExporterOutput) {
    const auto pTrack = getOrAddTrackByLocation(trackLocation());
    ASSERT_TRUE(pTrack);
    PlaylistDAO& playlistDao = internalCollection()->getPlaylistDAO();
    const int playlistId = playlistDao.createPlaylist(QStringLiteral("XML Set"));
    ASSERT_GE(playlistId, 0);
    ASSERT_TRUE(playlistDao.appendTrackToPlaylist(pTrack->getId(), playlistId));

    RekordboxXmlExporter exporter(trackCollectionManager());
    const QString xml = exporter.exportToString();
    ASSERT_FALSE(xml.isEmpty());

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result = importer.importFromString(xml);
    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(1, result.tracksReused);
    EXPECT_EQ(0, result.tracksAdded);
    EXPECT_EQ(1, result.playlistsReplaced);

    EXPECT_EQ(1, playlistDao.getPlaylists(PlaylistDAO::PLHT_NOT_HIDDEN).size());
    const int reimportedId = playlistDao.getPlaylistIdFromName(QStringLiteral("XML Set"));
    ASSERT_GE(reimportedId, 0);
    const QList<TrackId> members = playlistDao.getTrackIdsInPlaylistOrder(reimportedId);
    ASSERT_EQ(1, members.size());
    EXPECT_EQ(pTrack->getId(), members.first());
}

TEST_F(RekordboxXmlImporterTest, RoundTripsRekordboxOnlyMetadata) {
    auto pTrack = getOrAddTrackByLocation(trackLocation());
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
    ASSERT_EQ(TrackCollectionManager::SaveTrackResult::Saved,
            trackCollectionManager()->saveTrack(pTrack));

    RekordboxXmlExporter exporter(trackCollectionManager());
    const QString xml = exporter.exportToString();
    ASSERT_FALSE(xml.isEmpty());
    EXPECT_TRUE(xml.contains(QLatin1String("Label=\"Hospital\"")));
    EXPECT_TRUE(xml.contains(QLatin1String("OriginalArtist=\"Original\"")));
    EXPECT_TRUE(xml.contains(QLatin1String("MixName=\"Extended Mix\"")));

    // Clear the fields, then let the import restore them from the document.
    pTrack->setLabel(QString());
    pTrack->setOriginalArtist(QString());
    pTrack->setRemixer(QString());
    pTrack->setLyricist(QString());
    pTrack->setMixName(QString());
    pTrack->setDiscNumber(QString());
    pTrack->setReleaseDate(QString());
    pTrack->setMessage(QString());
    pTrack->setPublish(false);
    pTrack->setHotcueAutoload(true);
    const TrackId trackId = pTrack->getId();
    ASSERT_EQ(TrackCollectionManager::SaveTrackResult::Saved,
            trackCollectionManager()->saveTrack(pTrack));

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result = importer.importFromString(xml);
    ASSERT_TRUE(result.success) << result.error.toStdString();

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
}

TEST_F(RekordboxXmlImporterTest, ImportsFromFile) {
    const QString collection = QStringLiteral(
            "    <TRACK TrackID=\"1\" Name=\"Fixture\" Location=\"%1\"/>")
                                       .arg(xmlFileUrl(trackLocation()));

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("collection.xml"));
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_GT(file.write(makeDocument(collection, QString(), 1).toUtf8()), 0);
    file.close();

    RekordboxXmlImporter importer(trackCollectionManager());
    const RekordboxXmlImportResult result = importer.importFromFile(path);
    ASSERT_TRUE(result.success) << result.error.toStdString();
    EXPECT_EQ(1, result.tracksAdded);
}

} // namespace rekordbox
} // namespace mixxx
