#include "library/libraryrelocator.h"

#include <QDirIterator>
#include <QFileInfo>
#include <QSqlQuery>
#include <QVariant>

#include "library/dao/trackdao.h"
#include "library/relocatedtrack.h"
#include "library/trackcollection.h"
#include "sources/soundsourceproxy.h"
#include "track/globaltrackcache.h"
#include "track/trackref.h"

namespace {

void setError(QString* pError, const QString& message) {
    if (pError != nullptr) {
        *pError = message;
    }
}

} // namespace

LibraryRelocator::LibraryRelocator(TrackCollection* pTrackCollection)
        : m_pTrackCollection(pTrackCollection) {
}

QString LibraryRelocator::trackLocation(const TrackId& trackId) const {
    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral(
            "SELECT track_locations.location FROM library "
            "JOIN track_locations ON track_locations.id = library.location "
            "WHERE library.id = :id"));
    query.bindValue(QStringLiteral(":id"), trackId.toVariant());
    if (!query.exec() || !query.next()) {
        return QString();
    }
    return query.value(0).toString();
}

bool LibraryRelocator::relocate(const TrackId& trackId,
        const QString& newPath,
        QString* pError) const {
    const QString oldLocation = trackLocation(trackId);
    if (oldLocation.isEmpty()) {
        setError(pError, QStringLiteral("The track is not in the collection."));
        return false;
    }
    return applyLocation(trackId, oldLocation, newPath, pError);
}

bool LibraryRelocator::applyLocation(const TrackId& trackId,
        const QString& oldLocation,
        const QString& newLocation,
        QString* pError) const {
    const QFileInfo fileInfo(newLocation);
    if (!fileInfo.exists() || !fileInfo.isFile()) {
        setError(pError, QStringLiteral("The selected file does not exist."));
        return false;
    }
    if (!SoundSourceProxy::isFileNameSupported(fileInfo.fileName())) {
        setError(pError, QStringLiteral("The selected file is not a supported audio file."));
        return false;
    }

    QSqlQuery query(m_pTrackCollection->database());
    query.prepare(QStringLiteral(
            "SELECT track_locations.id FROM library "
            "JOIN track_locations ON track_locations.id = library.location "
            "WHERE library.id = :id"));
    query.bindValue(QStringLiteral(":id"), trackId.toVariant());
    if (!query.exec() || !query.next()) {
        setError(pError, QStringLiteral("The track is not in the collection."));
        return false;
    }
    const QVariant locationId = query.value(0);

    query.prepare(QStringLiteral(
            "SELECT id FROM track_locations "
            "WHERE location = :location AND id <> :id"));
    query.bindValue(QStringLiteral(":location"), fileInfo.absoluteFilePath());
    query.bindValue(QStringLiteral(":id"), locationId);
    if (query.exec() && query.next()) {
        setError(pError, QStringLiteral("Another track already points at that file."));
        return false;
    }

    if (!m_pTrackCollection->database().transaction()) {
        setError(pError, QStringLiteral("Could not start the relocation transaction."));
        return false;
    }
    query.prepare(QStringLiteral(
            "UPDATE track_locations SET location = :location, "
            "directory = :directory, filename = :filename, filesize = :filesize, "
            "fs_deleted = 0, needs_verification = 0 WHERE id = :id"));
    query.bindValue(QStringLiteral(":location"), fileInfo.absoluteFilePath());
    query.bindValue(QStringLiteral(":directory"), fileInfo.absolutePath());
    query.bindValue(QStringLiteral(":filename"), fileInfo.fileName());
    query.bindValue(QStringLiteral(":filesize"), fileInfo.size());
    query.bindValue(QStringLiteral(":id"), locationId);
    if (!query.exec()) {
        m_pTrackCollection->database().rollback();
        setError(pError, QStringLiteral("Could not update the track location."));
        return false;
    }
    if (!m_pTrackCollection->database().commit()) {
        m_pTrackCollection->database().rollback();
        setError(pError, QStringLiteral("Could not commit the relocation."));
        return false;
    }

    RelocatedTrack relocated(
            TrackRef::fromFilePath(oldLocation, trackId),
            TrackRef::fromFilePath(fileInfo.absoluteFilePath()));
    m_pTrackCollection->getTrackDAO().slotDatabaseTracksRelocated({relocated});
    GlobalTrackCacheLocker().relocateCachedTracks(&m_pTrackCollection->getTrackDAO());
    return true;
}

int LibraryRelocator::autoRelocate(const QList<TrackId>& trackIds,
        const QStringList& roots,
        QSet<TrackId>* pMissed,
        QString* pError) const {
    int relocated = 0;
    for (const TrackId& trackId : trackIds) {
        const QString oldLocation = trackLocation(trackId);
        if (oldLocation.isEmpty() || QFileInfo::exists(oldLocation)) {
            continue;
        }
        const QString fileName = QFileInfo(oldLocation).fileName();
        bool found = false;
        for (const QString& root : roots) {
            if (root.isEmpty() || !QFileInfo(root).isDir()) {
                continue;
            }
            QDirIterator it(root,
                    QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString candidate = it.next();
                if (QFileInfo(candidate).fileName() != fileName) {
                    continue;
                }
                if (applyLocation(trackId, oldLocation, candidate, pError)) {
                    ++relocated;
                    found = true;
                    break;
                }
            }
            if (found) {
                break;
            }
        }
        if (!found && pMissed != nullptr) {
            pMissed->insert(trackId);
        }
    }
    return relocated;
}

int LibraryRelocator::relocateByLocation(const QList<TrackId>& trackIds,
        const QString& from,
        const QString& to,
        QString* pError) const {
    int relocated = 0;
    for (const TrackId& trackId : trackIds) {
        const QString oldLocation = trackLocation(trackId);
        if (oldLocation.isEmpty() || !oldLocation.startsWith(from)) {
            continue;
        }
        const QString newLocation = to + oldLocation.mid(from.size());
        if (applyLocation(trackId, oldLocation, newLocation, pError)) {
            ++relocated;
        }
    }
    return relocated;
}
