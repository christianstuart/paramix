#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include "track/trackid.h"

class TrackCollection;

/// Per-track relocation for the Missing Files workflow.
class LibraryRelocator {
  public:
    explicit LibraryRelocator(TrackCollection* pTrackCollection);

    QString trackLocation(const TrackId& trackId) const;

    /// Points one track at `newPath`. Refuses a path that is missing, not an
    /// audio file, or already held by another track.
    bool relocate(const TrackId& trackId,
            const QString& newPath,
            QString* pError = nullptr) const;

    /// Finds missing tracks by file name below `roots`, in the order given.
    /// Returns how many were relocated; `pMissed` receives the rest.
    int autoRelocate(const QList<TrackId>& trackIds,
            const QStringList& roots,
            QSet<TrackId>* pMissed = nullptr,
            QString* pError = nullptr) const;

    /// Applies a directory prefix change, as rekordbox's "relocate using the
    /// location of this track" does.
    int relocateByLocation(const QList<TrackId>& trackIds,
            const QString& from,
            const QString& to,
            QString* pError = nullptr) const;

  private:
    bool applyLocation(const TrackId& trackId,
            const QString& oldLocation,
            const QString& newLocation,
            QString* pError) const;

    TrackCollection* const m_pTrackCollection;
};
