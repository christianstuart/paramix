#include "library/export/rekordbox/rekordboxexportmanifest.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>

namespace mixxx {
namespace rekordbox {

namespace {

const QString kTracksKey = QStringLiteral("tracks");
const QString kTrackIdKey = QStringLiteral("trackId");
const QString kSourceLocationKey = QStringLiteral("sourceLocation");
const QString kRelativePathKey = QStringLiteral("relativePath");
const QString kSizeKey = QStringLiteral("size");
const QString kModifiedMsKey = QStringLiteral("modifiedMs");
const QString kArtworkPathKey = QStringLiteral("artworkPath");

} // namespace

RekordboxExportManifest RekordboxExportManifest::read(const QDir& deviceRoot) {
    RekordboxExportManifest manifest;
    QFile file(deviceRoot.filePath(relativePath()));
    if (!file.open(QIODevice::ReadOnly)) {
        return manifest;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        return manifest;
    }
    const QJsonObject root = document.object();
    manifest.version = root.value(QStringLiteral("version")).toInt(kVersion);
    manifest.application = root.value(QStringLiteral("application"))
                                   .toString(QStringLiteral("Paramix"));
    manifest.deviceName = root.value(QStringLiteral("deviceName")).toString();
    manifest.exportedAt = root.value(QStringLiteral("exportedAt")).toString();
    manifest.playlistCount = root.value(QStringLiteral("playlistCount")).toInt();
    const QJsonArray tracks = root.value(kTracksKey).toArray();
    manifest.tracks.reserve(tracks.size());
    for (const QJsonValue& value : tracks) {
        if (!value.isObject()) {
            continue;
        }
        const QJsonObject object = value.toObject();
        RekordboxManifestTrack track;
        track.trackId = static_cast<quint32>(
                object.value(kTrackIdKey).toInteger(0));
        track.sourceLocation = object.value(kSourceLocationKey).toString();
        track.relativePath = object.value(kRelativePathKey).toString();
        track.size = object.value(kSizeKey).toInteger(0);
        track.modifiedMs = object.value(kModifiedMsKey).toInteger(0);
        track.artworkPath = object.value(kArtworkPathKey).toString();
        if (track.trackId != 0 && !track.sourceLocation.isEmpty()) {
            manifest.tracks.append(track);
        }
    }
    return manifest;
}

bool RekordboxExportManifest::write(const QDir& deviceRoot, QString* pError) const {
    QJsonObject root;
    root.insert(QStringLiteral("version"), kVersion);
    root.insert(QStringLiteral("application"), application);
    root.insert(QStringLiteral("deviceName"), deviceName);
    root.insert(QStringLiteral("exportedAt"),
            exportedAt.isEmpty()
                    ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate)
                    : exportedAt);
    root.insert(QStringLiteral("playlistCount"), playlistCount);
    QJsonArray tracks;
    for (const RekordboxManifestTrack& track : this->tracks) {
        QJsonObject object;
        object.insert(kTrackIdKey, static_cast<qint64>(track.trackId));
        object.insert(kSourceLocationKey, track.sourceLocation);
        object.insert(kRelativePathKey, track.relativePath);
        object.insert(kSizeKey, track.size);
        object.insert(kModifiedMsKey, track.modifiedMs);
        object.insert(kArtworkPathKey, track.artworkPath);
        tracks.append(object);
    }
    root.insert(kTracksKey, tracks);

    const QString path = deviceRoot.filePath(relativePath());
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (pError) {
            *pError = QStringLiteral("Could not create %1.").arg(QFileInfo(path).absolutePath());
        }
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (pError) {
            *pError = QStringLiteral("Could not write %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        if (pError) {
            *pError = QStringLiteral("Could not write %1: %2").arg(path, file.errorString());
        }
        return false;
    }
    return true;
}

const RekordboxManifestTrack* RekordboxExportManifest::findByLocation(
        const QString& sourceLocation) const {
    for (const RekordboxManifestTrack& track : tracks) {
        if (track.sourceLocation == sourceLocation) {
            return &track;
        }
    }
    return nullptr;
}

const RekordboxManifestTrack* RekordboxExportManifest::findByTrackId(
        quint32 trackId) const {
    for (const RekordboxManifestTrack& track : tracks) {
        if (track.trackId == trackId) {
            return &track;
        }
    }
    return nullptr;
}

bool RekordboxExportManifest::isUnchanged(const RekordboxManifestTrack& entry,
        const QFileInfo& sourceInfo) {
    return entry.size == sourceInfo.size() &&
            entry.modifiedMs == sourceInfo.lastModified().toMSecsSinceEpoch();
}

} // namespace rekordbox
} // namespace mixxx
