#include "library/export/rekordbox/rekordboxxmlexporter.h"

#include <QFile>
#include <QSet>
#include <QSqlQuery>
#include <QUrl>
#include <QXmlStreamWriter>
#include <QtDebug>
#include <algorithm>
#include <functional>
#include <map>
#include <vector>

#include "library/dao/playlistdao.h"
#include "library/dao/playlistfolderdao.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "track/cue.h"
#include "track/track.h"

namespace mixxx {
namespace rekordbox {

namespace {

QString xmlFileUrl(const QString& path) {
    QString url = QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
    // rekordbox writes file://localhost; QUrl writes file:///.
    if (url.startsWith(QStringLiteral("file:///"))) {
        url.replace(0, 7, QStringLiteral("file://localhost"));
    }
    return url;
}

QString bpmText(double bpm) {
    return QString::number(bpm, 'f', 2);
}

} // namespace

RekordboxXmlExporter::RekordboxXmlExporter(
        TrackCollectionManager* pTrackCollectionManager)
        : m_pTrackCollectionManager(pTrackCollectionManager) {
}

QString RekordboxXmlExporter::exportToString() const {
    if (m_pTrackCollectionManager == nullptr) {
        return QString();
    }
    TrackCollection* pCollection = m_pTrackCollectionManager->internalCollection();
    PlaylistDAO& playlistDao = pCollection->getPlaylistDAO();
    PlaylistFolderDao& folderDao = pCollection->getPlaylistFolderDAO();

    QSqlQuery query(pCollection->database());
    if (!query.exec(QStringLiteral(
                "SELECT library.id FROM library JOIN track_locations "
                "ON track_locations.id = library.location "
                "WHERE COALESCE(library.mixxx_deleted, 0) = 0 "
                "ORDER BY library.artist COLLATE NOCASE, "
                "library.album COLLATE NOCASE, library.tracknumber, "
                "library.title COLLATE NOCASE"))) {
        return QString();
    }
    QList<TrackId> trackIds;
    QSet<TrackId> collectionIds;
    while (query.next()) {
        const TrackId id(query.value(0));
        trackIds.append(id);
        collectionIds.insert(id);
    }

    QString output;
    QXmlStreamWriter writer(&output);
    writer.setAutoFormatting(true);
    writer.writeStartDocument();
    writer.writeStartElement(QStringLiteral("DJ_PLAYLISTS"));
    writer.writeAttribute(QStringLiteral("Version"), QStringLiteral("1.0.0"));
    writer.writeStartElement(QStringLiteral("PRODUCT"));
    writer.writeAttribute(QStringLiteral("Name"), QStringLiteral("Paramix"));
    writer.writeAttribute(QStringLiteral("Version"), QStringLiteral("0.1"));
    writer.writeAttribute(QStringLiteral("Company"), QStringLiteral("Paramix"));
    writer.writeEndElement();

    writer.writeStartElement(QStringLiteral("COLLECTION"));
    writer.writeAttribute(QStringLiteral("Entries"),
            QString::number(trackIds.size()));
    for (const TrackId& trackId : std::as_const(trackIds)) {
        const TrackPointer pTrack =
                m_pTrackCollectionManager->getTrackById(trackId);
        if (!pTrack) {
            continue;
        }
        writer.writeStartElement(QStringLiteral("TRACK"));
        writer.writeAttribute(QStringLiteral("TrackID"), trackId.toString());
        writer.writeAttribute(QStringLiteral("Name"), pTrack->getTitle());
        writer.writeAttribute(QStringLiteral("Artist"), pTrack->getArtist());
        writer.writeAttribute(QStringLiteral("Album"), pTrack->getAlbum());
        writer.writeAttribute(QStringLiteral("Genre"), pTrack->getGenre());
        writer.writeAttribute(QStringLiteral("Label"), pTrack->getLabel());
        writer.writeAttribute(QStringLiteral("OriginalArtist"),
                pTrack->getOriginalArtist());
        writer.writeAttribute(QStringLiteral("Remixer"), pTrack->getRemixer());
        writer.writeAttribute(QStringLiteral("Lyricist"), pTrack->getLyricist());
        writer.writeAttribute(QStringLiteral("MixName"), pTrack->getMixName());
        writer.writeAttribute(QStringLiteral("DiscNumber"), pTrack->getDiscNumber());
        writer.writeAttribute(QStringLiteral("ReleaseDate"), pTrack->getReleaseDate());
        writer.writeAttribute(QStringLiteral("Message"), pTrack->getMessage());
        writer.writeAttribute(QStringLiteral("Publish"),
                pTrack->getPublish() ? QStringLiteral("1") : QStringLiteral("0"));
        writer.writeAttribute(QStringLiteral("HotCueAutoLoad"),
                pTrack->getHotcueAutoload() ? QStringLiteral("1") : QStringLiteral("0"));
        writer.writeAttribute(QStringLiteral("TotalTime"),
                QString::number(qMax(0, pTrack->getDurationSecondsInt())));
        writer.writeAttribute(QStringLiteral("Year"), pTrack->getYear());
        writer.writeAttribute(QStringLiteral("AverageBpm"),
                bpmText(pTrack->getBpm()));
        writer.writeAttribute(QStringLiteral("DateAdded"),
                pTrack->getDateAdded().toString(QStringLiteral("yyyy-MM-dd")));
        writer.writeAttribute(QStringLiteral("Comments"), pTrack->getComment());
        writer.writeAttribute(QStringLiteral("PlayCount"),
                QString::number(pTrack->getTimesPlayed()));
        writer.writeAttribute(QStringLiteral("Rating"),
                QString::number(std::clamp(pTrack->getRating(), 0, 5) * 51));
        writer.writeAttribute(QStringLiteral("Tonality"), pTrack->getKeyText());
        writer.writeAttribute(QStringLiteral("Location"),
                xmlFileUrl(pTrack->getLocation()));

        const auto sampleRate = pTrack->getSampleRate();
        if (sampleRate.isValid() && sampleRate.value() > 0.0) {
            const double rate = sampleRate.value();
            for (const CuePointer& pCue : pTrack->getCuePoints()) {
                if (!pCue) {
                    continue;
                }
                const int type = static_cast<int>(pCue->getType());
                const int hotcue = pCue->getHotCue();
                const bool loop = pCue->getLengthFrames() > 0;
                if (type != static_cast<int>(mixxx::CueType::HotCue) &&
                        type != static_cast<int>(mixxx::CueType::MainCue) &&
                        type != static_cast<int>(mixxx::CueType::Loop)) {
                    continue;
                }
                const double start = pCue->getPosition().value() / rate;
                writer.writeStartElement(QStringLiteral("POSITION_MARK"));
                writer.writeAttribute(QStringLiteral("Name"), pCue->getLabel());
                writer.writeAttribute(QStringLiteral("Type"),
                        loop ? QStringLiteral("4") : QStringLiteral("0"));
                writer.writeAttribute(QStringLiteral("Start"),
                        QString::number(start, 'f', 3));
                if (loop) {
                    const double end = start +
                            pCue->getLengthFrames() / rate;
                    writer.writeAttribute(QStringLiteral("End"),
                            QString::number(end, 'f', 3));
                }
                writer.writeAttribute(QStringLiteral("Num"),
                        QString::number(hotcue >= 0 ? hotcue : -1));
                writer.writeEndElement();
            }
        }
        writer.writeEndElement();
    }
    writer.writeEndElement();

    writer.writeStartElement(QStringLiteral("PLAYLISTS"));
    const QList<PlaylistFolder> folders = folderDao.allFolders();
    QMap<int, QList<PlaylistFolder>> foldersByParent;
    for (const PlaylistFolder& folder : folders) {
        foldersByParent[folder.parentId].append(folder);
    }
    QList<QPair<int, QString>> playlists =
            playlistDao.getPlaylists(PlaylistDAO::PLHT_NOT_HIDDEN);
    std::sort(playlists.begin(), playlists.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });

    struct Child {
        bool folder = false;
        int id = 0;
        QString name;
        int position = 0;
    };

    std::function<void(int)> writeChildren = [&](int parentId) {
        std::vector<Child> children;
        for (const PlaylistFolder& folder : foldersByParent.value(parentId)) {
            children.push_back(Child{true,
                    folder.id,
                    folder.name,
                    folder.position});
        }
        for (const auto& idAndName : std::as_const(playlists)) {
            if (playlistDao.getFolderId(idAndName.first) == parentId ||
                    (parentId == kInvalidPlaylistId &&
                            playlistDao.getFolderId(idAndName.first) ==
                                    kInvalidPlaylistId)) {
                children.push_back(Child{false,
                        idAndName.first,
                        idAndName.second,
                        playlistDao.getPlaylistPosition(idAndName.first)});
            }
        }
        std::sort(children.begin(), children.end(), [](const Child& a, const Child& b) {
            if (a.position != b.position) {
                return a.position < b.position;
            }
            return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
        });
        for (const Child& child : children) {
            if (child.folder) {
                int childCount = 0;
                for (const PlaylistFolder& sub : foldersByParent.value(child.id)) {
                    Q_UNUSED(sub);
                    ++childCount;
                }
                for (const auto& idAndName : std::as_const(playlists)) {
                    if (playlistDao.getFolderId(idAndName.first) == child.id) {
                        ++childCount;
                    }
                }
                writer.writeStartElement(QStringLiteral("NODE"));
                writer.writeAttribute(QStringLiteral("Type"), QStringLiteral("0"));
                writer.writeAttribute(QStringLiteral("Name"), child.name);
                writer.writeAttribute(QStringLiteral("Count"),
                        QString::number(childCount));
                writeChildren(child.id);
                writer.writeEndElement();
            } else {
                writer.writeStartElement(QStringLiteral("NODE"));
                writer.writeAttribute(QStringLiteral("Type"), QStringLiteral("1"));
                writer.writeAttribute(QStringLiteral("Name"), child.name);
                writer.writeAttribute(QStringLiteral("KeyType"),
                        QStringLiteral("0"));
                const QList<TrackId> members =
                        playlistDao.getTrackIdsInPlaylistOrder(child.id);
                writer.writeAttribute(QStringLiteral("Entries"),
                        QString::number(members.size()));
                for (const TrackId& trackId : members) {
                    if (!collectionIds.contains(trackId)) {
                        continue;
                    }
                    writer.writeStartElement(QStringLiteral("TRACK"));
                    writer.writeAttribute(QStringLiteral("Key"),
                            trackId.toString());
                    writer.writeEndElement();
                }
                writer.writeEndElement();
            }
        }
    };

    writer.writeStartElement(QStringLiteral("NODE"));
    writer.writeAttribute(QStringLiteral("Type"), QStringLiteral("0"));
    writer.writeAttribute(QStringLiteral("Name"), QStringLiteral("ROOT"));
    writeChildren(kInvalidPlaylistId);
    writer.writeEndElement();

    writer.writeEndElement(); // PLAYLISTS
    writer.writeEndElement(); // DJ_PLAYLISTS
    writer.writeEndDocument();
    return output;
}

bool RekordboxXmlExporter::exportToFile(const QString& path, QString* pError) const {
    const QString xml = exportToString();
    if (xml.isEmpty()) {
        if (pError) {
            *pError = QStringLiteral("Could not read the collection.");
        }
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (pError) {
            *pError = QStringLiteral("Could not open %1 for writing.").arg(path);
        }
        return false;
    }
    if (file.write(xml.toUtf8()) != xml.toUtf8().size()) {
        if (pError) {
            *pError = QStringLiteral("Could not write %1.").arg(path);
        }
        return false;
    }
    return true;
}

} // namespace rekordbox
} // namespace mixxx
