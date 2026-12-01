#include "library/export/rekordbox/rekordboxxmlimporter.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtDebug>
#include <algorithm>
#include <cmath>

#include "library/dao/playlistdao.h"
#include "library/dao/playlistfolderdao.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "track/cue.h"
#include "track/track.h"
#include "track/trackref.h"

namespace mixxx {
namespace rekordbox {

namespace {

struct ParsedCue {
    int num = -1;
    double startSeconds = 0.0;
    bool hasEnd = false;
    double endSeconds = 0.0;
};

struct ParsedTrack {
    QString xmlId;
    QString title;
    QString artist;
    QString album;
    // Genre is intentionally not imported: `Track` has no public setter and
    // the file tags already carry it for newly added tracks.
    QString keyText;
    QString comment;
    QString dateAdded;
    QString year;
    QString locationUrl;
    // rekordbox-only fields
    QString label;
    QString originalArtist;
    QString remixer;
    QString lyricist;
    QString mixName;
    QString discNumber;
    QString releaseDate;
    QString message;
    bool publish = false;
    bool hotcueAutoload = true;
    bool hasHotcueAutoload = false;
    int playCount = 0;
    int rating = 0;
    double bpm = 0.0;
    QList<ParsedCue> cues;
};

struct ParsedNode {
    bool folder = false;
    QString name;
    QList<ParsedNode> children;
    QList<QString> trackKeys;
};

struct ParsedDocument {
    QList<ParsedTrack> tracks;
    QList<ParsedNode> nodes;
};

QString attribute(const QXmlStreamAttributes& attributes, const QString& name) {
    return attributes.value(name).toString();
}

ParsedCue parseCue(const QXmlStreamAttributes& attributes) {
    ParsedCue cue;
    const QString num = attribute(attributes, QStringLiteral("Num")).trimmed();
    cue.num = num.isEmpty() ? -1 : num.toInt();
    cue.startSeconds = attribute(attributes, QStringLiteral("Start")).trimmed().toDouble();
    const QString end = attribute(attributes, QStringLiteral("End")).trimmed();
    if (!end.isEmpty()) {
        cue.hasEnd = true;
        cue.endSeconds = end.toDouble();
    }
    return cue;
}

ParsedTrack parseTrack(QXmlStreamReader& reader) {
    ParsedTrack track;
    const QXmlStreamAttributes attributes = reader.attributes();
    track.xmlId = attribute(attributes, QStringLiteral("TrackID"));
    track.title = attribute(attributes, QStringLiteral("Name"));
    track.artist = attribute(attributes, QStringLiteral("Artist"));
    track.album = attribute(attributes, QStringLiteral("Album"));
    track.keyText = attribute(attributes, QStringLiteral("Tonality"));
    track.comment = attribute(attributes, QStringLiteral("Comments"));
    track.dateAdded = attribute(attributes, QStringLiteral("DateAdded"));
    track.year = attribute(attributes, QStringLiteral("Year"));
    track.locationUrl = attribute(attributes, QStringLiteral("Location"));
    track.label = attribute(attributes, QStringLiteral("Label"));
    track.originalArtist = attribute(attributes, QStringLiteral("OriginalArtist"));
    track.remixer = attribute(attributes, QStringLiteral("Remixer"));
    track.lyricist = attribute(attributes, QStringLiteral("Lyricist"));
    track.mixName = attribute(attributes, QStringLiteral("MixName"));
    track.discNumber = attribute(attributes, QStringLiteral("DiscNumber"));
    track.releaseDate = attribute(attributes, QStringLiteral("ReleaseDate"));
    track.message = attribute(attributes, QStringLiteral("Message"));
    track.publish = attribute(attributes, QStringLiteral("Publish")).toInt() != 0;
    const QString hotcueAutoload =
            attribute(attributes, QStringLiteral("HotCueAutoLoad"));
    if (!hotcueAutoload.isEmpty()) {
        track.hasHotcueAutoload = true;
        track.hotcueAutoload = hotcueAutoload.toInt() != 0;
    }
    track.playCount = attribute(attributes, QStringLiteral("PlayCount")).toInt();
    track.rating = attribute(attributes, QStringLiteral("Rating")).toInt();
    track.bpm = attribute(attributes, QStringLiteral("AverageBpm")).toDouble();

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && reader.name() == QLatin1String("TRACK")) {
            break;
        }
        if (reader.isStartElement() &&
                reader.name() == QLatin1String("POSITION_MARK")) {
            track.cues.append(parseCue(reader.attributes()));
        }
    }
    return track;
}

ParsedNode parseNode(QXmlStreamReader& reader) {
    ParsedNode node;
    const QXmlStreamAttributes attributes = reader.attributes();
    node.folder = attribute(attributes, QStringLiteral("Type")).trimmed() !=
            QLatin1String("1");
    node.name = attribute(attributes, QStringLiteral("Name"));

    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && reader.name() == QLatin1String("NODE")) {
            break;
        }
        if (reader.isStartElement()) {
            if (reader.name() == QLatin1String("NODE")) {
                node.children.append(parseNode(reader));
            } else if (reader.name() == QLatin1String("TRACK")) {
                node.trackKeys.append(
                        attribute(reader.attributes(), QStringLiteral("Key")));
            }
        }
    }
    return node;
}

void parseCollection(QXmlStreamReader& reader, ParsedDocument* pDocument) {
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && reader.name() == QLatin1String("COLLECTION")) {
            return;
        }
        if (reader.isStartElement() && reader.name() == QLatin1String("TRACK")) {
            pDocument->tracks.append(parseTrack(reader));
        }
    }
}

void parsePlaylists(QXmlStreamReader& reader, ParsedDocument* pDocument) {
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isEndElement() && reader.name() == QLatin1String("PLAYLISTS")) {
            return;
        }
        if (reader.isStartElement() && reader.name() == QLatin1String("NODE")) {
            ParsedNode node = parseNode(reader);
            // The document wraps its real tree in a single ROOT folder. Drop
            // that wrapper so its children become the library's top level.
            if (pDocument->nodes.isEmpty() &&
                    node.name.compare(QLatin1String("ROOT"), Qt::CaseInsensitive) == 0) {
                pDocument->nodes = node.children;
            } else {
                pDocument->nodes.append(node);
            }
        }
    }
}

bool parseDocument(const QString& xml, ParsedDocument* pDocument, QString* pError) {
    QXmlStreamReader reader(xml);
    bool sawRoot = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        const auto name = reader.name();
        if (name == QLatin1String("DJ_PLAYLISTS")) {
            sawRoot = true;
        } else if (name == QLatin1String("COLLECTION")) {
            parseCollection(reader, pDocument);
        } else if (name == QLatin1String("PLAYLISTS")) {
            parsePlaylists(reader, pDocument);
        }
    }
    if (reader.hasError()) {
        if (pError) {
            *pError = QStringLiteral("Could not parse the XML at line %1: %2")
                              .arg(reader.lineNumber())
                              .arg(reader.errorString());
        }
        return false;
    }
    if (!sawRoot) {
        if (pError) {
            *pError = QStringLiteral("The file is not a rekordbox DJ_PLAYLISTS document.");
        }
        return false;
    }
    return true;
}

QString filePathFromLocation(const QString& location) {
    if (location.isEmpty() ||
            !location.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        return QString();
    }
    // Strip `file:`, the `//` authority marker and rekordbox's `localhost`
    // host. Qt's QUrl::toLocalFile() keeps `//localhost/` on some platforms,
    // so decode the pieces by hand.
    QString rest = location.mid(5);
    if (rest.startsWith(QLatin1String("//"))) {
        rest = rest.mid(2);
    }
    if (rest.startsWith(QLatin1String("localhost"), Qt::CaseInsensitive)) {
        rest = rest.mid(9);
    }
    if (!rest.startsWith(QLatin1Char('/'))) {
        return QString();
    }
#ifdef _WIN32
    // `file:///C:/Users/...` decodes with a leading slash before the drive.
    if (rest.size() > 2 && rest.at(2) == QLatin1Char(':')) {
        rest = rest.mid(1);
    }
#endif
    return QUrl::fromPercentEncoding(rest.toUtf8());
}

int ratingToStars(int rating) {
    // rekordbox stores 0, 51, 102, 153, 204, 255; round to the nearest star.
    return std::clamp((rating + 25) / 51, 0, 5);
}

void applyTrackMetadata(const TrackPointer& pTrack, const ParsedTrack& track) {
    if (!track.title.isEmpty()) {
        pTrack->setTitle(track.title);
    }
    if (!track.artist.isEmpty()) {
        pTrack->setArtist(track.artist);
    }
    if (!track.album.isEmpty()) {
        pTrack->setAlbum(track.album);
    }
    if (!track.keyText.isEmpty()) {
        pTrack->setKeyText(track.keyText);
    }
    if (!track.comment.isEmpty()) {
        pTrack->setComment(track.comment);
    }
    if (!track.year.isEmpty()) {
        pTrack->setYear(track.year);
    }
    if (track.rating > 0) {
        pTrack->setRating(ratingToStars(track.rating));
    }
    if (track.bpm > 0.0) {
        pTrack->trySetBpm(track.bpm);
    }
    if (track.playCount > 0) {
        pTrack->resetPlayCounter(track.playCount);
    }
    if (!track.dateAdded.isEmpty()) {
        const QDate date = QDate::fromString(track.dateAdded, QStringLiteral("yyyy-MM-dd"));
        if (date.isValid()) {
            pTrack->setDateAdded(QDateTime(date, QTime(0, 0)));
        }
    }
}

void applyRekordboxMetadata(const TrackPointer& pTrack, const ParsedTrack& track) {
    if (!track.label.isEmpty()) {
        pTrack->setLabel(track.label);
    }
    if (!track.originalArtist.isEmpty()) {
        pTrack->setOriginalArtist(track.originalArtist);
    }
    if (!track.remixer.isEmpty()) {
        pTrack->setRemixer(track.remixer);
    }
    if (!track.lyricist.isEmpty()) {
        pTrack->setLyricist(track.lyricist);
    }
    if (!track.mixName.isEmpty()) {
        pTrack->setMixName(track.mixName);
    }
    if (!track.discNumber.isEmpty()) {
        pTrack->setDiscNumber(track.discNumber);
    }
    if (!track.releaseDate.isEmpty()) {
        pTrack->setReleaseDate(track.releaseDate);
    }
    if (!track.message.isEmpty()) {
        pTrack->setMessage(track.message);
    }
    if (track.publish) {
        pTrack->setPublish(true);
    }
    if (track.hasHotcueAutoload) {
        pTrack->setHotcueAutoload(track.hotcueAutoload);
    }
}

bool hasEquivalentCue(const QList<CuePointer>& existing,
        mixxx::CueType type,
        int hotCue,
        double startSeconds,
        double sampleRate) {
    for (const CuePointer& pCue : existing) {
        if (!pCue || pCue->getType() != type) {
            continue;
        }
        if ((type == mixxx::CueType::HotCue || type == mixxx::CueType::Loop) &&
                hotCue >= mixxx::kFirstHotCueIndex) {
            if (pCue->getHotCue() == hotCue) {
                return true;
            }
            continue;
        }
        const double existingStart = pCue->getPosition().value() / sampleRate;
        if (std::abs(existingStart - startSeconds) < 0.5) {
            return true;
        }
    }
    return false;
}

int importCues(const TrackPointer& pTrack, const ParsedTrack& track) {
    const auto sampleRate = pTrack->getSampleRate();
    if (!sampleRate.isValid() || sampleRate.value() <= 0.0) {
        return 0;
    }
    const double rate = sampleRate.value();
    QList<CuePointer> known = pTrack->getCuePoints();
    int added = 0;
    for (const ParsedCue& parsed : track.cues) {
        if (parsed.startSeconds < 0.0) {
            continue;
        }
        const bool loop = parsed.hasEnd && parsed.endSeconds > parsed.startSeconds;
        mixxx::CueType type;
        int hotCue = Cue::kNoHotCue;
        if (loop) {
            type = mixxx::CueType::Loop;
            hotCue = parsed.num >= 0 ? parsed.num : Cue::kNoHotCue;
        } else if (parsed.num >= 0) {
            type = mixxx::CueType::HotCue;
            hotCue = parsed.num;
        } else {
            type = mixxx::CueType::MainCue;
        }
        if (hasEquivalentCue(known, type, hotCue, parsed.startSeconds, rate)) {
            continue;
        }
        const mixxx::audio::FramePos startPosition(parsed.startSeconds * rate);
        const mixxx::audio::FramePos endPosition = loop
                ? mixxx::audio::FramePos(parsed.endSeconds * rate)
                : mixxx::audio::FramePos();
        CuePointer pCue = pTrack->createAndAddCue(type, hotCue, startPosition, endPosition);
        if (pCue) {
            known.append(pCue);
            ++added;
        }
    }
    return added;
}

int findReusableFolder(PlaylistFolderDao& folderDao,
        int parentId,
        const QString& name,
        const QSet<int>& claimed) {
    for (const PlaylistFolder& folder : folderDao.foldersInParent(parentId)) {
        if (!claimed.contains(folder.id) && folder.name == name) {
            return folder.id;
        }
    }
    return kInvalidPlaylistId;
}

int findReusablePlaylist(PlaylistDAO& playlistDao,
        int folderId,
        const QString& name,
        const QSet<int>& claimed) {
    for (int playlistId : playlistDao.getPlaylistIdsInFolder(folderId)) {
        if (!claimed.contains(playlistId) &&
                playlistDao.getPlaylistName(playlistId) == name) {
            return playlistId;
        }
    }
    return kInvalidPlaylistId;
}

/// State shared while walking the document's tree. Track and folder IDs live
/// in separate tables, so they are tracked in separate claimed sets.
struct ImportState {
    QHash<QString, TrackId> resolvedTrackIds;
    QSet<int> claimedFolders;
    QSet<int> claimedPlaylists;
};

void importNodes(PlaylistDAO& playlistDao,
        PlaylistFolderDao& folderDao,
        const QList<ParsedNode>& nodes,
        int parentFolderId,
        const RekordboxXmlImportOptions& options,
        ImportState* pState,
        RekordboxXmlImportResult* pResult) {
    for (const ParsedNode& node : nodes) {
        if (node.folder) {
            int folderId = kInvalidPlaylistId;
            if (options.replaceExistingPlaylists) {
                folderId = findReusableFolder(
                        folderDao, parentFolderId, node.name, pState->claimedFolders);
            }
            if (folderId == kInvalidPlaylistId) {
                folderId = folderDao.createFolder(node.name, parentFolderId);
                if (folderId != kInvalidPlaylistId) {
                    ++pResult->foldersCreated;
                }
            }
            if (folderId == kInvalidPlaylistId) {
                qWarning() << "rekordbox XML import: could not create folder" << node.name;
                continue;
            }
            pState->claimedFolders.insert(folderId);
            importNodes(playlistDao,
                    folderDao,
                    node.children,
                    folderId,
                    options,
                    pState,
                    pResult);
            continue;
        }

        int playlistId = kInvalidPlaylistId;
        bool replaced = false;
        if (options.replaceExistingPlaylists) {
            playlistId = findReusablePlaylist(
                    playlistDao, parentFolderId, node.name, pState->claimedPlaylists);
        }
        if (playlistId != kInvalidPlaylistId) {
            replaced = true;
        } else {
            playlistId = playlistDao.createPlaylist(node.name,
                    PlaylistDAO::PLHT_NOT_HIDDEN,
                    parentFolderId);
            if (playlistId != kInvalidPlaylistId) {
                ++pResult->playlistsCreated;
            }
        }
        if (playlistId == kInvalidPlaylistId) {
            qWarning() << "rekordbox XML import: could not create playlist" << node.name;
            continue;
        }
        pState->claimedPlaylists.insert(playlistId);

        QList<TrackId> members;
        QSet<TrackId> seen;
        for (const QString& key : node.trackKeys) {
            const auto it = pState->resolvedTrackIds.constFind(key);
            if (it == pState->resolvedTrackIds.constEnd()) {
                continue;
            }
            if (seen.contains(*it)) {
                continue;
            }
            seen.insert(*it);
            members.append(*it);
        }
        if (replaced) {
            ++pResult->playlistsReplaced;
            playlistDao.clearPlaylist(playlistId);
        }
        if (!members.isEmpty()) {
            playlistDao.appendTracksToPlaylist(members, playlistId);
        }
    }
}

} // namespace

RekordboxXmlImporter::RekordboxXmlImporter(
        TrackCollectionManager* pTrackCollectionManager)
        : m_pTrackCollectionManager(pTrackCollectionManager) {
}

RekordboxXmlImportResult RekordboxXmlImporter::importFromFile(
        const QString& path,
        const RekordboxXmlImportOptions& options) {
    RekordboxXmlImportResult result;
    if (m_pTrackCollectionManager == nullptr) {
        result.error = QStringLiteral("The library is not available.");
        return result;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Could not open %1 for reading.").arg(path);
        return result;
    }
    const QByteArray data = file.readAll();
    return importFromString(QString::fromUtf8(data), options);
}

RekordboxXmlImportResult RekordboxXmlImporter::importFromString(
        const QString& xml,
        const RekordboxXmlImportOptions& options) {
    RekordboxXmlImportResult result;
    if (m_pTrackCollectionManager == nullptr) {
        result.error = QStringLiteral("The library is not available.");
        return result;
    }

    ParsedDocument document;
    QString parseError;
    if (!parseDocument(xml, &document, &parseError)) {
        result.error = parseError;
        return result;
    }

    TrackCollection* pCollection = m_pTrackCollectionManager->internalCollection();
    if (pCollection == nullptr) {
        result.error = QStringLiteral("The library is not available.");
        return result;
    }

    ImportState state;
    for (const ParsedTrack& parsed : document.tracks) {
        const QString path = filePathFromLocation(parsed.locationUrl);
        if (path.isEmpty()) {
            ++result.tracksSkipped;
            result.skippedTracks.append(
                    QStringLiteral("%1: not a local file location").arg(parsed.title));
            continue;
        }
        if (!QFileInfo(path).isFile()) {
            ++result.tracksSkipped;
            result.skippedTracks.append(
                    QStringLiteral("%1: %2 not found").arg(parsed.title, path));
            continue;
        }

        bool alreadyInLibrary = false;
        TrackPointer pTrack;
        if (options.addMissingTracks) {
            pTrack = m_pTrackCollectionManager->getOrAddTrack(
                    TrackRef::fromFilePath(path), &alreadyInLibrary);
        } else {
            pTrack = m_pTrackCollectionManager->getTrackByRef(
                    TrackRef::fromFilePath(path));
            alreadyInLibrary = pTrack != nullptr;
        }
        if (!pTrack || !pTrack->getId().isValid()) {
            ++result.tracksSkipped;
            result.skippedTracks.append(
                    QStringLiteral("%1: could not be added to the collection")
                            .arg(parsed.title));
            continue;
        }

        if (alreadyInLibrary) {
            ++result.tracksReused;
        } else {
            ++result.tracksAdded;
            if (options.applyMetadataToNewTracks) {
                applyTrackMetadata(pTrack, parsed);
            }
        }
        applyRekordboxMetadata(pTrack, parsed);
        if (options.importCues) {
            result.cuesImported += importCues(pTrack, parsed);
        }
        if (pTrack->isDirty()) {
            m_pTrackCollectionManager->saveTrack(pTrack);
        }
        if (!parsed.xmlId.isEmpty()) {
            state.resolvedTrackIds.insert(parsed.xmlId, pTrack->getId());
        }
    }

    importNodes(pCollection->getPlaylistDAO(),
            pCollection->getPlaylistFolderDAO(),
            document.nodes,
            kInvalidPlaylistId,
            options,
            &state,
            &result);

    result.success = true;
    return result;
}

} // namespace rekordbox
} // namespace mixxx
