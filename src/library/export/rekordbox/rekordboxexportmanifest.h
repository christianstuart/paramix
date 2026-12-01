#pragma once

#include <QDir>
#include <QFileInfo>
#include <QString>
#include <QVector>

#include "track/trackid.h"

namespace mixxx {
namespace rekordbox {

/// One audio file recorded by a previous export.
struct RekordboxManifestTrack {
    quint32 trackId = 0;
    QString sourceLocation;
    /// Device-relative path, for example `Contents/Artist/Track.mp3`.
    QString relativePath;
    qint64 size = 0;
    qint64 modifiedMs = 0;
    /// Media path of the exported artwork, empty when the track has none.
    QString artworkPath;
};

/// The Paramix-owned manifest below `PIONEER/paramix/export.json`.
///
/// It records only the files Paramix wrote, so a later sync can reuse them and
/// remove stale files without ever touching files it does not own.
class RekordboxExportManifest {
  public:
    static constexpr int kVersion = 1;
    static QString relativePath() {
        return QStringLiteral("PIONEER/paramix/export.json");
    }

    /// Reads the manifest below `deviceRoot`. A missing or unreadable manifest
    /// yields an empty one, never an error.
    static RekordboxExportManifest read(const QDir& deviceRoot);
    /// Writes the manifest below `deviceRoot`, creating the directory.
    bool write(const QDir& deviceRoot, QString* pError = nullptr) const;

    const RekordboxManifestTrack* findByLocation(const QString& sourceLocation) const;
    const RekordboxManifestTrack* findByTrackId(quint32 trackId) const;
    /// True when the manifest entry still matches the source file's size and
    /// modification time.
    static bool isUnchanged(const RekordboxManifestTrack& entry,
            const QFileInfo& sourceInfo);

    int version = kVersion;
    QString application = QStringLiteral("Paramix");
    QString deviceName;
    QString exportedAt;
    QVector<RekordboxManifestTrack> tracks;
    /// Number of playlists and folders written to the PDB.
    int playlistCount = 0;
};

} // namespace rekordbox
} // namespace mixxx
