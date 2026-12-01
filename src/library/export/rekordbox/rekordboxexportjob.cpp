#include "library/export/rekordbox/rekordboxexportjob.h"

#include <mp3guessenc.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

#include "library/dao/analysisdao.h"
#include "library/dao/playlistdao.h"
#include "library/dao/playlistfolderdao.h"
#include "library/export/rekordbox/rekordboxanlzwriter.h"
#include "library/export/rekordbox/rekordboxexportmanifest.h"
#include "library/export/rekordbox/rekordboxexportrequest.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_rekordboxexportjob.cpp"
#include "track/track.h"
#include "util/thread_affinity.h"
#include "waveform/waveformfactory.h"

namespace mixxx {
namespace rekordbox {

namespace {

constexpr qint64 kFreeSpaceSlackBytes = 16 * 1024 * 1024;
constexpr int kAnalysisFolderSize = 1000;

const QStringList kSupportedFileTypes = {
        QStringLiteral("aac"),
        QStringLiteral("aiff"),
        QStringLiteral("alac"),
        QStringLiteral("flac"),
        QStringLiteral("m4a"),
        QStringLiteral("mp3"),
        QStringLiteral("wav"),
};

struct ExportCancelled {};

[[noreturn]] void fail(const QString& message) {
    throw std::runtime_error(message.toUtf8().toStdString());
}

void writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        fail(QStringLiteral("Could not write %1: %2").arg(path, file.errorString()));
    }
    if (file.write(bytes) != bytes.size()) {
        fail(QStringLiteral("Could not write %1: %2").arg(path, file.errorString()));
    }
}

/// Copies while trying a hard link first: the staging and device trees are on
/// the same filesystem, so an unchanged file needs no extra space. Falls back
/// to a regular copy on filesystems such as FAT/exFAT.
bool linkOrCopy(const QString& source, const QString& destination) {
    if (QFileInfo::exists(destination)) {
        QFile::remove(destination);
    }
    if (QFile::link(source, destination)) {
        return true;
    }
    return QFile::copy(source, destination);
}

bool copyDirectoryFiles(const QString& sourceDir, const QString& destinationDir) {
    const QDir source(sourceDir);
    if (!source.exists()) {
        return false;
    }
    if (!QDir().mkpath(destinationDir)) {
        return false;
    }
    bool ok = true;
    for (const QString& name : source.entryList(QDir::Files)) {
        if (!linkOrCopy(source.filePath(name), QDir(destinationDir).filePath(name))) {
            ok = false;
        }
    }
    return ok;
}

/// Writes the track's cover art below `PIONEER/Artwork` and returns the
/// device-relative path, or an empty string when there is no artwork.
QString exportTrackArtwork(const TrackPointer& pTrack,
        const QDir& stageDir,
        quint32 trackId) {
    const CoverInfo coverInfo = pTrack->getCoverInfoWithLocation();
    if (!coverInfo.hasImage()) {
        return QString();
    }
    const CoverInfo::LoadedImage loaded = coverInfo.loadImage(pTrack);
    if (loaded.result != CoverInfo::LoadedImage::Result::Ok ||
            loaded.image.isNull()) {
        return QString();
    }
    const QString relativePath =
            QStringLiteral("PIONEER/Artwork/%1.jpg").arg(trackId);
    const QString path = stageDir.filePath(relativePath);
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        return QString();
    }
    if (!loaded.image.save(path, "JPG", 90)) {
        return QString();
    }
    return relativePath;
}

/// Reads back the staged tree and reports the first missing or truncated file.
QString verifyStagedExport(const QDir& stageDir,
        const RekordboxExportManifest& manifest) {
    for (const RekordboxManifestTrack& track : manifest.tracks) {
        const QFileInfo audio(stageDir.filePath(track.relativePath));
        if (!audio.isFile()) {
            return QStringLiteral("Verification failed: %1 is missing.").arg(track.relativePath);
        }
        if (track.size > 0 && audio.size() != track.size) {
            return QStringLiteral("Verification failed: %1 has %2 bytes, expected %3.")
                    .arg(track.relativePath)
                    .arg(audio.size())
                    .arg(track.size);
        }
        const QString analyzeDir =
                stageDir.filePath(analysisMediaDir(track.trackId).mid(1));
        const QFileInfo analyzeDat(QDir(analyzeDir).filePath(QStringLiteral("ANLZ0000.DAT")));
        if (!analyzeDat.isFile()) {
            return QStringLiteral("Verification failed: ANLZ data for track %1 is missing.")
                    .arg(track.trackId);
        }
        if (!track.artworkPath.isEmpty()) {
            const QFileInfo artwork(stageDir.filePath(track.artworkPath));
            if (!artwork.isFile()) {
                return QStringLiteral("Verification failed: %1 is missing.")
                        .arg(track.artworkPath);
            }
        }
    }
    const QFileInfo pdb(stageDir.filePath(QStringLiteral("PIONEER/rekordbox/export.pdb")));
    if (!pdb.isFile() || pdb.size() <= 0) {
        return QStringLiteral("Verification failed: export.pdb is missing or empty.");
    }
    return QString();
}

void addTimingOffset(QVector<AnlzBeat>* pBeats,
        QVector<AnlzCue>* pCues,
        int offsetMs) {
    if (offsetMs <= 0) {
        return;
    }
    const auto add = [offsetMs](quint32 timeMs) {
        return static_cast<quint32>(std::min<quint64>(
                static_cast<quint64>(timeMs) + static_cast<quint64>(offsetMs),
                std::numeric_limits<quint32>::max()));
    };
    for (AnlzBeat& beat : *pBeats) {
        beat.timeMs = add(beat.timeMs);
    }
    for (AnlzCue& cue : *pCues) {
        cue.timeMs = add(cue.timeMs);
        if (cue.isLoop) {
            cue.loopEndMs = add(cue.loopEndMs);
        }
    }
}

} // namespace

PdbLibrary buildPdbLibrary(const QVector<RekordboxTrackInfo>& tracks,
        const QVector<RekordboxPlaylistInfo>& playlists,
        const QString& deviceName,
        const QDate& exportDate) {
    PdbLibrary library;
    library.property.deviceName = deviceName;
    library.property.createdDate = exportDate.toString(QStringLiteral("yyyy-MM-dd"));

    QHash<QString, quint32> artistIds;
    QHash<QString, quint32> albumIds;
    QHash<QString, quint32> genreIds;
    QHash<QString, quint32> keyIds;
    quint32 nextArtistId = 1;
    quint32 nextAlbumId = 1;
    quint32 nextGenreId = 1;
    quint32 nextKeyId = 1;

    QSet<quint32> exportedTrackIds;
    for (const RekordboxTrackInfo& info : tracks) {
        exportedTrackIds.insert(info.id);

        PdbTrack track;
        track.id = info.id;
        track.title = info.title;
        track.filename = info.filename;
        track.filePath = info.mediaPath;
        track.analyzePath = info.analyzePath;
        track.comment = info.comment;
        track.durationSec = static_cast<quint16>(
                std::min<quint32>(info.durationSec, std::numeric_limits<quint16>::max()));
        track.tempoX100 = info.tempoX100;
        track.year = info.year;
        track.trackNumber = info.trackNumber;
        track.discNumber = info.discNumber;
        track.playCount = info.playCount;
        track.rating = static_cast<quint8>(std::min<quint8>(info.rating, 5));
        track.bitrate = info.bitrate;
        track.sampleRate = info.sampleRate;
        track.fileSize = info.fileSize;
        track.dateAdded = info.dateAdded;
        track.dateCreated = info.dateCreated;
        track.releaseDate = info.releaseDate;
        track.mixName = info.mixName;
        track.hotCueAutoLoad = info.hotCueAutoLoad;

        const auto intern = [](const QString& name,
                                    QHash<QString, quint32>* pIds,
                                    quint32* pNextId) -> quint32 {
            if (name.isEmpty()) {
                return 0;
            }
            auto it = pIds->find(name);
            if (it != pIds->end()) {
                return *it;
            }
            const quint32 id = (*pNextId)++;
            pIds->insert(name, id);
            return id;
        };

        track.artistId = intern(info.artist, &artistIds, &nextArtistId);
        track.genreId = intern(info.genre, &genreIds, &nextGenreId);
        track.keyId = intern(info.keyText, &keyIds, &nextKeyId);

        if (!info.album.isEmpty()) {
            const QString albumArtist = info.albumArtist.isEmpty() ? info.artist : info.albumArtist;
            const quint32 albumArtistId = intern(
                    albumArtist, &artistIds, &nextArtistId);
            const QString albumKey = albumArtist + QChar(0x1f) + info.album;
            auto it = albumIds.find(albumKey);
            if (it == albumIds.end()) {
                const quint32 id = nextAlbumId++;
                albumIds.insert(albumKey, id);
                library.albums.append(
                        PdbAlbum{id, albumArtistId, info.album});
                it = albumIds.find(albumKey);
            }
            track.albumId = *it;
        }

        library.tracks.append(track);
    }

    QVector<QPair<quint32, QString>> namedRows;
    namedRows.reserve(artistIds.size());
    for (auto it = artistIds.constBegin(); it != artistIds.constEnd(); ++it) {
        namedRows.append({it.value(), it.key()});
    }
    std::sort(namedRows.begin(), namedRows.end());
    for (const auto& row : std::as_const(namedRows)) {
        library.artists.append(PdbArtist{row.first, row.second});
    }

    namedRows.clear();
    namedRows.reserve(genreIds.size());
    for (auto it = genreIds.constBegin(); it != genreIds.constEnd(); ++it) {
        namedRows.append({it.value(), it.key()});
    }
    std::sort(namedRows.begin(), namedRows.end());
    for (const auto& row : std::as_const(namedRows)) {
        library.genres.append(PdbGenre{row.first, row.second});
    }

    namedRows.clear();
    namedRows.reserve(keyIds.size());
    for (auto it = keyIds.constBegin(); it != keyIds.constEnd(); ++it) {
        namedRows.append({it.value(), it.key()});
    }
    std::sort(namedRows.begin(), namedRows.end());
    for (const auto& row : std::as_const(namedRows)) {
        library.keys.append(PdbKey{row.first, row.second});
    }

    quint32 nextPlaylistId = 1;
    for (const RekordboxPlaylistInfo& playlist : playlists) {
        const quint32 playlistId = playlist.id != 0
                ? playlist.id
                : nextPlaylistId;
        nextPlaylistId = std::max(nextPlaylistId, playlistId + 1);
        const quint32 parentId = playlist.id != 0 ? playlist.parentId : 0;
        const quint32 sortOrder = playlist.id != 0
                ? playlist.sortOrder
                : playlistId - 1;
        library.playlists.append(PdbPlaylistNode{playlistId,
                parentId,
                sortOrder,
                playlist.isFolder,
                playlist.name});
        if (playlist.isFolder) {
            continue;
        }

        quint32 entryIndex = 0;
        for (const quint32 trackId : playlist.trackIds) {
            if (!exportedTrackIds.contains(trackId)) {
                continue;
            }
            library.entries.append(
                    PdbPlaylistEntry{entryIndex++, trackId, playlistId});
        }
    }

    return library;
}

QString sanitizePathComponent(const QString& text) {
    static const QRegularExpression invalidChars(
            QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"));
    QString sanitized = text;
    sanitized.replace(invalidChars, QStringLiteral("_"));
    sanitized = sanitized.trimmed();
    while (sanitized.endsWith(QChar('.')) || sanitized.endsWith(QChar(' '))) {
        sanitized.chop(1);
    }
    if (sanitized.isEmpty()) {
        return QStringLiteral("Unknown");
    }
    return sanitized.left(100);
}

QString trackRelativePath(
        const QString& artist, const QString& album, const QString& filename, quint32 trackId) {
    return QStringLiteral("Contents/%1/%2/%3 - %4")
            .arg(sanitizePathComponent(artist),
                    sanitizePathComponent(album),
                    QString::number(trackId),
                    sanitizePathComponent(filename));
}

QString mediaPath(const QString& relativePath) {
    QString path = relativePath;
    path.replace(QChar('\\'), QChar('/'));
    if (!path.startsWith(QChar('/'))) {
        path.prepend(QChar('/'));
    }
    return path;
}

QString analysisMediaDir(quint32 trackId) {
    const quint32 folder = (trackId - 1) / kAnalysisFolderSize + 1;
    return QStringLiteral("/PIONEER/USBANLZ/P%1/%2")
            .arg(folder, 3, 10, QChar('0'))
            .arg(trackId, 8, 10, QChar('0'));
}

QString analysisMediaPath(quint32 trackId) {
    return analysisMediaDir(trackId) + QStringLiteral("/ANLZ0000.DAT");
}

int mp3TimingOffsetMs(const QString& location) {
    if (!location.endsWith(QStringLiteral(".mp3"), Qt::CaseInsensitive)) {
        return 0;
    }
    const int timingShiftCase = mp3guessenc_timing_shift_case(location.toStdString().c_str());
    switch (timingShiftCase) {
#ifdef __COREAUDIO__
    case EXIT_CODE_CASE_A:
        return 12;
    case EXIT_CODE_CASE_B:
        return 13;
    case EXIT_CODE_CASE_C:
        return 26;
    case EXIT_CODE_CASE_D:
        return 50;
#elif defined(__MAD__)
    case EXIT_CODE_CASE_A:
    case EXIT_CODE_CASE_D:
        return 26;
#elif defined(__FFMPEG__)
    case EXIT_CODE_CASE_D:
        return 26;
#endif
    default:
        return 0;
    }
}

RekordboxExportJob::RekordboxExportJob(QObject* parent,
        TrackCollectionManager* pTrackCollectionManager,
        QSharedPointer<RekordboxExportRequest> pRequest)
        : QThread{parent},
          m_pTrackCollectionManager(pTrackCollectionManager),
          m_pRequest{std::move(pRequest)} {
    if (parent != nullptr) {
        DEBUG_ASSERT_QOBJECT_THREAD_AFFINITY(m_pTrackCollectionManager);
    } else {
        DEBUG_ASSERT(m_pTrackCollectionManager);
        moveToThread(m_pTrackCollectionManager->thread());
    }
}

RekordboxExportJob::~RekordboxExportJob() = default;

void RekordboxExportJob::loadIds(
        const QSet<CrateId>& crateIds, const QSet<int>& playlistIds) {
    DEBUG_ASSERT_QOBJECT_THREAD_AFFINITY(m_pTrackCollectionManager);
    m_lastErrorMessage.clear();
    m_playlists.clear();

    PlaylistDAO& playlistDao =
            m_pTrackCollectionManager->internalCollection()->getPlaylistDAO();
    PlaylistFolderDao& folderDao =
            m_pTrackCollectionManager->internalCollection()->getPlaylistFolderDAO();
    const bool wholeLibrary = crateIds.isEmpty() && playlistIds.isEmpty();

    if (wholeLibrary) {
        QSet<TrackRef> trackRefs;
        const auto dirInfos = m_pTrackCollectionManager->internalCollection()
                                      ->getDirectoryDAO()
                                      .loadAllDirectories();
        for (const mixxx::FileInfo& dirInfo : dirInfos) {
            const auto refs = m_pTrackCollectionManager->internalCollection()
                                      ->getTrackDAO()
                                      .getAllTrackRefs(dirInfo.toQDir());
            for (const auto& ref : refs) {
                trackRefs.insert(ref);
            }
        }
        m_trackRefs = QList<TrackRef>{trackRefs.begin(), trackRefs.end()};
    } else {
        QSet<TrackRef> trackRefs;
        for (const auto& crateId : crateIds) {
            auto result = m_pTrackCollectionManager->internalCollection()
                                  ->crates()
                                  .selectCrateTracksSorted(crateId);
            while (result.next()) {
                const auto trackId = result.trackId();
                const auto location = m_pTrackCollectionManager->internalCollection()
                                              ->getTrackDAO()
                                              .getTrackLocation(trackId);
                trackRefs.insert(TrackRef::fromFilePath(location, trackId));
            }
        }
        for (const auto& playlistId : playlistIds) {
            const auto trackIds = playlistDao.getTrackIds(playlistId);
            for (const auto& trackId : trackIds) {
                const auto location = m_pTrackCollectionManager->internalCollection()
                                              ->getTrackDAO()
                                              .getTrackLocation(trackId);
                trackRefs.insert(TrackRef::fromFilePath(location, trackId));
            }
        }
        m_trackRefs = QList<TrackRef>{trackRefs.begin(), trackRefs.end()};
    }

    QSet<int> wantedPlaylists = playlistIds;
    if (wholeLibrary) {
        for (const auto& idAndName : playlistDao.getPlaylists(
                     PlaylistDAO::PLHT_NOT_HIDDEN)) {
            wantedPlaylists.insert(idAndName.first);
        }
    }

    // Folders selected for the PDB tree. A selected playlist brings its parent
    // folder chain so the exported tree keeps the nesting the user built.
    QSet<int> wantedFolders;
    if (wholeLibrary) {
        for (const PlaylistFolder& folder : folderDao.allFolders()) {
            wantedFolders.insert(folder.id);
        }
    } else {
        for (const int playlistId : std::as_const(wantedPlaylists)) {
            int folderId = playlistDao.getFolderId(playlistId);
            while (folderId != kInvalidPlaylistId && !wantedFolders.contains(folderId)) {
                wantedFolders.insert(folderId);
                folderId = folderDao.folderParentId(folderId);
            }
        }
    }

    // Assign stable PDB ids: folders first, then playlists.
    QHash<int, quint32> folderPdbIds;
    quint32 nextPdbId = 1;
    QList<PlaylistFolder> folders = folderDao.allFolders();
    std::sort(folders.begin(), folders.end(), [](const PlaylistFolder& a,
                                                      const PlaylistFolder& b) {
        if (a.parentId != b.parentId) {
            return a.parentId < b.parentId;
        }
        if (a.position != b.position) {
            return a.position < b.position;
        }
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    for (const PlaylistFolder& folder : std::as_const(folders)) {
        if (wantedFolders.contains(folder.id)) {
            folderPdbIds.insert(folder.id, nextPdbId++);
        }
    }

    QHash<int, quint32> playlistPdbIds;
    QList<QPair<int, QString>> allPlaylists =
            playlistDao.getPlaylists(PlaylistDAO::PLHT_NOT_HIDDEN);
    std::sort(allPlaylists.begin(), allPlaylists.end(), [](const auto& a,
                                                               const auto& b) {
        return a.first < b.first;
    });
    for (const auto& idAndName : std::as_const(allPlaylists)) {
        if (wantedPlaylists.contains(idAndName.first)) {
            playlistPdbIds.insert(idAndName.first, nextPdbId++);
        }
    }

    for (const PlaylistFolder& folder : std::as_const(folders)) {
        if (!wantedFolders.contains(folder.id)) {
            continue;
        }
        RekordboxPlaylistInfo info;
        info.name = folder.name;
        info.id = folderPdbIds.value(folder.id);
        info.parentId = folderPdbIds.value(folder.parentId, 0);
        info.sortOrder = static_cast<quint32>(std::max(0, folder.position));
        info.isFolder = true;
        m_playlists.append(info);
    }
    for (const auto& idAndName : std::as_const(allPlaylists)) {
        if (!wantedPlaylists.contains(idAndName.first)) {
            continue;
        }
        RekordboxPlaylistInfo info;
        info.name = idAndName.second;
        info.id = playlistPdbIds.value(idAndName.first);
        info.parentId = folderPdbIds.value(
                playlistDao.getFolderId(idAndName.first), 0);
        info.sortOrder = static_cast<quint32>(
                std::max(0, playlistDao.getPlaylistPosition(idAndName.first)));
        info.dbId = idAndName.first;
        m_playlists.append(info);
    }

    std::sort(m_trackRefs.begin(),
            m_trackRefs.end(),
            [](const TrackRef& lhs, const TrackRef& rhs) {
                return lhs.getId() < rhs.getId();
            });

    if (m_trackRefs.isEmpty()) {
        m_lastErrorMessage = QStringLiteral("No tracks were selected for export.");
    }
}

void RekordboxExportJob::loadTrack(const TrackRef& trackRef) {
    DEBUG_ASSERT_QOBJECT_THREAD_AFFINITY(m_pTrackCollectionManager);
    m_lastErrorMessage.clear();

    m_pLastLoadedTrack = m_pTrackCollectionManager->getTrackByRef(trackRef);
    if (!m_pLastLoadedTrack) {
        m_lastErrorMessage = QStringLiteral("Could not load track %1.")
                                     .arg(trackRef.getLocation());
        return;
    }

    auto& analysisDao = m_pTrackCollectionManager->internalCollection()->getAnalysisDAO();
    const auto waveformAnalyses = analysisDao.getAnalysesForTrackByType(
            m_pLastLoadedTrack->getId(), AnalysisDao::TYPE_WAVEFORM);
    if (!waveformAnalyses.isEmpty()) {
        m_pLastLoadedWaveform.reset(
                WaveformFactory::loadWaveformFromAnalysis(waveformAnalyses.first()));
    } else {
        m_pLastLoadedWaveform.reset();
    }
}

void RekordboxExportJob::loadPlaylist(int playlistId) {
    DEBUG_ASSERT_QOBJECT_THREAD_AFFINITY(m_pTrackCollectionManager);
    m_lastLoadedPlaylistTrackIds =
            m_pTrackCollectionManager->internalCollection()
                    ->getPlaylistDAO()
                    .getTrackIdsInPlaylistOrder(playlistId);
}

void RekordboxExportJob::run() {
    try {
        if (!m_pRequest->deviceRoot.exists()) {
            fail(QStringLiteral("The export directory %1 does not exist.")
                            .arg(m_pRequest->deviceRoot.absolutePath()));
        }
        const QString rootPath = m_pRequest->deviceRoot.absolutePath();
        const bool hadPioneer = QFileInfo::exists(
                QDir(rootPath).filePath(QStringLiteral("PIONEER")));
        const bool hadContents = QFileInfo::exists(
                QDir(rootPath).filePath(QStringLiteral("Contents")));
        if ((hadPioneer || hadContents) && !m_pRequest->replaceExisting) {
            fail(QStringLiteral(
                    "The export directory already contains PIONEER or Contents. "
                    "Choose an empty device, replace the existing export, or "
                    "erase it first."));
        }

        // The previous manifest lets a re-export reuse unchanged files and
        // keep PDB ids and paths stable.
        const RekordboxExportManifest previousManifest =
                RekordboxExportManifest::read(QDir(rootPath));
        RekordboxExportManifest newManifest;
        quint32 nextTrackId = 1;
        for (const RekordboxManifestTrack& previous : previousManifest.tracks) {
            nextTrackId = std::max(nextTrackId, previous.trackId + 1);
        }
        int reusedTracks = 0;
        int artworkFiles = 0;

        QTemporaryDir stage(
                QDir(rootPath).filePath(QStringLiteral(".paramix-export-XXXXXX")));
        if (!stage.isValid()) {
            fail(QStringLiteral("Could not create a staging directory in %1.").arg(rootPath));
        }

        QMetaObject::invokeMethod(this,
                "loadIds",
                Qt::BlockingQueuedConnection,
                Q_ARG(QSet<CrateId>, m_pRequest->crateIdsToExport),
                Q_ARG(QSet<int>, m_pRequest->playlistIdsToExport));
        if (!m_lastErrorMessage.isEmpty()) {
            fail(m_lastErrorMessage);
        }

        qint64 requiredBytes = kFreeSpaceSlackBytes;
        for (const TrackRef& trackRef : std::as_const(m_trackRefs)) {
            const QFileInfo source(trackRef.getLocation());
            if (!source.exists()) {
                fail(QStringLiteral("The source file %1 does not exist.")
                                .arg(source.absoluteFilePath()));
            }
            requiredBytes += source.size();
        }
        const QStorageInfo storage(rootPath);
        if (storage.isValid() && storage.isReady() &&
                storage.bytesAvailable() < requiredBytes) {
            fail(QStringLiteral("Not enough free space in %1: need %2 MiB, have %3 MiB.")
                            .arg(rootPath)
                            .arg(requiredBytes / (1024 * 1024))
                            .arg(storage.bytesAvailable() / (1024 * 1024)));
        }

        emit jobMaximum(static_cast<int>(m_trackRefs.size() +
                m_playlists.size() + 4));
        int progress = 0;
        emit jobProgress(progress);

        const QDir stageDir(stage.path());
        QDir().mkpath(stageDir.filePath(QStringLiteral("PIONEER/rekordbox")));
        QDir().mkpath(stageDir.filePath(QStringLiteral("Contents")));

        QVector<RekordboxTrackInfo> trackInfos;
        QHash<TrackId, quint32> trackIds;
        trackInfos.reserve(m_trackRefs.size());

        for (const TrackRef& trackRef : std::as_const(m_trackRefs)) {
            QMetaObject::invokeMethod(this,
                    "loadTrack",
                    Qt::BlockingQueuedConnection,
                    Q_ARG(TrackRef, trackRef));
            if (!m_lastErrorMessage.isEmpty()) {
                fail(m_lastErrorMessage);
            }
            if (m_cancellationRequested.loadAcquire() != 0) {
                throw ExportCancelled{};
            }

            const TrackPointer pTrack = m_pLastLoadedTrack;
            if (!kSupportedFileTypes.contains(pTrack->getType().toLower())) {
                qInfo() << "Skipping" << pTrack->getFileInfo().fileName()
                        << "because rekordbox does not support" << pTrack->getType();
                ++progress;
                emit jobProgress(progress);
                continue;
            }
            const QFileInfo source(pTrack->getFileInfo().location());
            const RekordboxManifestTrack* pPrevious = m_pRequest->incremental
                    ? previousManifest.findByLocation(source.absoluteFilePath())
                    : nullptr;
            const bool canReuse = pPrevious != nullptr &&
                    RekordboxExportManifest::isUnchanged(*pPrevious, source);

            quint32 trackId = 0;
            QString relativePath;
            if (canReuse) {
                trackId = pPrevious->trackId;
                relativePath = pPrevious->relativePath;
            } else {
                trackId = nextTrackId++;
                relativePath = trackRelativePath(pTrack->getArtist(),
                        pTrack->getAlbum(),
                        source.fileName(),
                        trackId);
            }
            trackIds.insert(pTrack->getId(), trackId);
            const auto sampleRate = pTrack->getSampleRate();

            const QString destination = stageDir.filePath(relativePath);
            if (!QDir().mkpath(QFileInfo(destination).path())) {
                fail(QStringLiteral("Could not create %1.").arg(QFileInfo(destination).path()));
            }
            const QString analysisDir =
                    stageDir.filePath(analysisMediaDir(trackId).mid(1));
            if (!QDir().mkpath(analysisDir)) {
                fail(QStringLiteral("Could not create %1.").arg(analysisDir));
            }

            // Reuse unchanged audio and analysis from the live device tree.
            bool reused = false;
            if (canReuse) {
                const QString existingDestination = QDir(rootPath).filePath(relativePath);
                const QString existingAnalysisDir =
                        QDir(rootPath).filePath(analysisMediaDir(trackId).mid(1));
                if (QFileInfo(existingDestination).isFile() &&
                        linkOrCopy(existingDestination, destination) &&
                        copyDirectoryFiles(existingAnalysisDir, analysisDir)) {
                    reused = true;
                }
            }
            if (reused) {
                ++reusedTracks;
            } else {
                if (QFileInfo::exists(destination)) {
                    QFile::remove(destination);
                }
                if (!QFile::copy(source.absoluteFilePath(), destination)) {
                    fail(QStringLiteral("Could not copy %1 to %2.")
                                    .arg(source.absoluteFilePath(), destination));
                }

                const auto endPosition = sampleRate.isValid()
                        ? audio::FramePos(pTrack->getDuration() * sampleRate.value())
                        : audio::FramePos();
                QVector<AnlzBeat> beats;
                if (const auto pBeats = pTrack->getBeats()) {
                    beats = beatsFromBeats(*pBeats, endPosition);
                }
                QVector<AnlzCue> cues = cuesFromCues(pTrack->getCuePoints(), sampleRate);
                const int timingOffsetMs = mp3TimingOffsetMs(source.absoluteFilePath());
                addTimingOffset(&beats, &cues, timingOffsetMs);

                QVector<BandColumn> columns;
                const quint32 durationMs = static_cast<quint32>(std::min(
                        std::round(pTrack->getDuration() * 1000.0),
                        static_cast<double>(std::numeric_limits<quint32>::max())));
                if (m_pLastLoadedWaveform) {
                    columns = columnsForDuration(
                            columnsFromWaveform(*m_pLastLoadedWaveform), durationMs);
                }
                const AnalysisFiles files = AnlzWriter::author(
                        mediaPath(relativePath), beats, cues, columns);
                writeFile(QDir(analysisDir).filePath(QStringLiteral("ANLZ0000.DAT")), files.dat);
                writeFile(QDir(analysisDir).filePath(QStringLiteral("ANLZ0000.EXT")), files.ext);
                writeFile(QDir(analysisDir).filePath(QStringLiteral("ANLZ0000.2EX")), files.twoEx);
            }

            QString artworkPath;
            if (canReuse && !pPrevious->artworkPath.isEmpty()) {
                const QString existingArtwork =
                        QDir(rootPath).filePath(pPrevious->artworkPath);
                if (QFileInfo(existingArtwork).isFile() &&
                        linkOrCopy(existingArtwork,
                                stageDir.filePath(pPrevious->artworkPath))) {
                    artworkPath = pPrevious->artworkPath;
                }
            }
            if (artworkPath.isEmpty()) {
                artworkPath = exportTrackArtwork(pTrack, stageDir, trackId);
                if (!artworkPath.isEmpty()) {
                    ++artworkFiles;
                }
            }

            RekordboxTrackInfo info;
            info.id = trackId;
            info.title = pTrack->getTitle();
            info.artist = pTrack->getArtist();
            info.albumArtist = pTrack->getAlbumArtist();
            info.album = pTrack->getAlbum();
            info.genre = pTrack->getGenre();
            info.keyText = pTrack->getKeyText();
            info.comment = pTrack->getComment();
            info.filename = source.fileName();
            info.mediaPath = mediaPath(relativePath);
            info.analyzePath = analysisMediaPath(trackId);
            info.durationSec = static_cast<quint32>(
                    std::max(0, pTrack->getDurationSecondsInt()));
            info.tempoX100 = static_cast<quint32>(
                    std::max(0.0, std::round(pTrack->getBpm() * 100.0)));
            info.year = pTrack->getYear().toUShort();
            info.trackNumber = pTrack->getTrackNumber().toUShort();
            info.discNumber = pTrack->getDiscNumber().toUShort();
            info.releaseDate = pTrack->getReleaseDate();
            info.mixName = pTrack->getMixName();
            info.hotCueAutoLoad = pTrack->getHotcueAutoload();
            info.playCount = static_cast<quint16>(std::min(
                    pTrack->getTimesPlayed(), static_cast<int>(std::numeric_limits<quint16>::max())));
            info.rating = static_cast<quint8>(
                    std::clamp(pTrack->getRating(), 0, 5));
            info.bitrate = static_cast<quint32>(
                    std::max(0, pTrack->getBitrate()));
            info.sampleRate = static_cast<quint32>(
                    std::max(0, static_cast<int>(sampleRate.value())));
            info.fileSize = static_cast<quint32>(std::min<qint64>(
                    source.size(), std::numeric_limits<quint32>::max()));
            info.dateAdded = pTrack->getDateAdded().isValid()
                    ? pTrack->getDateAdded().toString(QStringLiteral("yyyy-MM-dd"))
                    : QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
            const QDateTime created = source.birthTime().isValid()
                    ? source.birthTime()
                    : source.lastModified();
            info.dateCreated = created.toString(QStringLiteral("yyyy-MM-dd"));
            trackInfos.append(info);

            RekordboxManifestTrack manifestTrack;
            manifestTrack.trackId = trackId;
            manifestTrack.sourceLocation = source.absoluteFilePath();
            manifestTrack.relativePath = relativePath;
            manifestTrack.size = source.size();
            manifestTrack.modifiedMs = source.lastModified().toMSecsSinceEpoch();
            manifestTrack.artworkPath = artworkPath;
            newManifest.tracks.append(manifestTrack);

            ++progress;
            emit jobProgress(progress);
        }

        QVector<RekordboxPlaylistInfo> playlists;
        int playlistCount = 0;
        if (trackInfos.isEmpty()) {
            fail(QStringLiteral(
                    "None of the selected tracks use a file type that rekordbox supports."));
        }
        for (RekordboxPlaylistInfo playlist : std::as_const(m_playlists)) {
            if (m_cancellationRequested.loadAcquire() != 0) {
                throw ExportCancelled{};
            }
            if (!playlist.isFolder) {
                QMetaObject::invokeMethod(this,
                        "loadPlaylist",
                        Qt::BlockingQueuedConnection,
                        Q_ARG(int, playlist.dbId));
                const auto& trackIdsInPlaylist = m_lastLoadedPlaylistTrackIds;
                playlist.trackIds.clear();
                for (const TrackId& trackId : trackIdsInPlaylist) {
                    if (const auto it = trackIds.constFind(trackId); it != trackIds.constEnd()) {
                        playlist.trackIds.append(*it);
                    }
                }
                ++playlistCount;
            }
            playlists.append(playlist);
            ++progress;
            emit jobProgress(progress);
        }

        QString deviceName = m_pRequest->deviceName;
        if (deviceName.isEmpty()) {
            deviceName = storage.displayName();
        }
        if (deviceName.isEmpty()) {
            deviceName = QStringLiteral("PARAMIX");
        }
        const PdbLibrary library = buildPdbLibrary(
                trackInfos, playlists, deviceName, QDate::currentDate());
        writeFile(stageDir.filePath(QStringLiteral("PIONEER/rekordbox/export.pdb")),
                PdbWriter::write(library));

        newManifest.deviceName = deviceName;
        newManifest.playlistCount = playlistCount;
        newManifest.exportedAt =
                QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        QString manifestError;
        if (!newManifest.write(stageDir, &manifestError)) {
            fail(manifestError);
        }

        // Verify the staged tree before swapping it in, so a truncated copy
        // never replaces a working export.
        const QString verificationError = verifyStagedExport(stageDir, newManifest);
        if (!verificationError.isEmpty()) {
            fail(verificationError);
        }

        ++progress;
        emit jobProgress(progress);

        QDir rootDir(rootPath);
        QString oldPioneer;
        QString oldContents;
        const auto backupName = [&rootPath](const QString& name) {
            for (int i = 0; i < 1000; ++i) {
                const QString candidate = QDir(rootPath).filePath(
                        QStringLiteral(".paramix-old-%1-%2")
                                .arg(name)
                                .arg(i));
                if (!QFileInfo::exists(candidate)) {
                    return candidate;
                }
            }
            return QDir(rootPath).filePath(
                    QStringLiteral(".paramix-old-%1").arg(name));
        };
        if (hadPioneer) {
            oldPioneer = backupName(QStringLiteral("PIONEER"));
            if (!rootDir.rename(QStringLiteral("PIONEER"),
                        QFileInfo(oldPioneer).fileName())) {
                fail(QStringLiteral("Could not set aside the old PIONEER folder."));
            }
        }
        if (hadContents) {
            oldContents = backupName(QStringLiteral("Contents"));
            if (!rootDir.rename(QStringLiteral("Contents"),
                        QFileInfo(oldContents).fileName())) {
                if (!oldPioneer.isEmpty()) {
                    rootDir.rename(QFileInfo(oldPioneer).fileName(),
                            QStringLiteral("PIONEER"));
                }
                fail(QStringLiteral("Could not set aside the old Contents folder."));
            }
        }
        const auto restoreOld = [&]() {
            if (!oldPioneer.isEmpty()) {
                rootDir.rename(QFileInfo(oldPioneer).fileName(),
                        QStringLiteral("PIONEER"));
            }
            if (!oldContents.isEmpty()) {
                rootDir.rename(QFileInfo(oldContents).fileName(),
                        QStringLiteral("Contents"));
            }
        };
        if (!rootDir.rename(stageDir.filePath(QStringLiteral("PIONEER")),
                    rootDir.filePath(QStringLiteral("PIONEER")))) {
            restoreOld();
            fail(QStringLiteral("Could not move PIONEER into %1.").arg(rootPath));
        }
        if (!rootDir.rename(stageDir.filePath(QStringLiteral("Contents")),
                    rootDir.filePath(QStringLiteral("Contents")))) {
            QDir(rootDir.filePath(QStringLiteral("PIONEER"))).removeRecursively();
            restoreOld();
            fail(QStringLiteral("Could not move Contents into %1.").arg(rootPath));
        }
        if (!oldPioneer.isEmpty()) {
            QDir(oldPioneer).removeRecursively();
        }
        if (!oldContents.isEmpty()) {
            QDir(oldContents).removeRecursively();
        }

        ++progress;
        emit jobProgress(progress);
        emit syncSummary(reusedTracks,
                std::max(0, static_cast<int>(trackInfos.size()) - reusedTracks),
                artworkFiles);
        emit completed(static_cast<int>(trackInfos.size()), playlistCount);
    } catch (const ExportCancelled&) {
        qInfo() << "Rekordbox export cancelled";
    } catch (const std::exception& e) {
        qWarning() << "Rekordbox export failed:" << e.what();
        m_lastErrorMessage = QString::fromUtf8(e.what());
        emit failed(m_lastErrorMessage);
    }
}

void RekordboxExportJob::slotCancel() {
    m_cancellationRequested = 1;
}

} // namespace rekordbox
} // namespace mixxx
