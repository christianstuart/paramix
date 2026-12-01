#pragma once

#include <QString>
#include <QStringList>

class TrackCollectionManager;

namespace mixxx {
namespace rekordbox {

/// Options that control how a `DJ_PLAYLISTS` document is merged into the
/// collection.
struct RekordboxXmlImportOptions {
    /// Add files that exist on disk but are not yet in the collection.
    bool addMissingTracks = true;
    /// Import `POSITION_MARK` cues and loops.
    bool importCues = true;
    /// Reuse a same-named sibling folder or playlist instead of adding a
    /// second one with the same name.
    bool replaceExistingPlaylists = true;
    /// Write the document's track metadata onto newly added tracks.
    bool applyMetadataToNewTracks = true;
};

/// A short summary of what importing a document did.
struct RekordboxXmlImportResult {
    bool success = false;
    QString error;

    /// Tracks added to the collection, and tracks that were already there.
    int tracksAdded = 0;
    int tracksReused = 0;
    /// Tracks that could not be resolved; `skippedTracks` says why.
    int tracksSkipped = 0;
    QStringList skippedTracks;

    int foldersCreated = 0;
    int playlistsCreated = 0;
    int playlistsReplaced = 0;

    int cuesImported = 0;
};

/// Reads rekordbox's `DJ_PLAYLISTS` XML into the collection.
///
/// This is the counterpart of `RekordboxXmlExporter`: it parses the collection
/// tracks (resolving or adding files by location), imports their
/// `POSITION_MARK` cues, and recreates the folder/playlist tree through
/// `PlaylistFolderDao` and `PlaylistDAO`.
class RekordboxXmlImporter {
  public:
    explicit RekordboxXmlImporter(TrackCollectionManager* pTrackCollectionManager);

    RekordboxXmlImportResult importFromFile(
            const QString& path,
            const RekordboxXmlImportOptions& options = RekordboxXmlImportOptions());
    RekordboxXmlImportResult importFromString(
            const QString& xml,
            const RekordboxXmlImportOptions& options = RekordboxXmlImportOptions());

  private:
    TrackCollectionManager* const m_pTrackCollectionManager;
};

} // namespace rekordbox
} // namespace mixxx
