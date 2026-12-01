#pragma once

#include <QString>
#include <QVariantList>

#include "library/smartplaylist/smartplaylistrule.h"

class TrackCollection;

/// Evaluates `Playlists.smart_rule` and materializes the result into the
/// playlist's `PlaylistTracks` rows.
///
/// Materializing keeps every existing playlist view, search, sort, export and
/// count path working. `PlaylistFeature` refreshes a smart playlist when it is
/// opened and after its rule is edited. The stored rule remains the source of
/// truth; the rows are a cache.
class SmartPlaylistService {
  public:
    explicit SmartPlaylistService(TrackCollection* pTrackCollection);

    /// Re-evaluates one intelligent playlist. Returns false when the rule is
    /// malformed or the query failed, leaving the previous rows in place.
    bool refresh(int playlistId) const;

    /// Re-evaluates every intelligent playlist in the library.
    int refreshAll() const;

    /// Builds the SQL predicate over `library`/`track_locations`. The values
    /// to bind are appended to `values` in placeholder order.
    static QString whereClause(const SmartPlaylistRule& rule,
            QVariantList* values);

  private:
    static QString columnFor(const QString& property);
    static bool isNumericProperty(const QString& property);
    static bool isDateProperty(const QString& property);
    static bool isBpmProperty(const QString& property);

    TrackCollection* const m_pTrackCollection;
};
