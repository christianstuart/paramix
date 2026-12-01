#pragma once

#include <QString>

class TrackCollectionManager;

namespace mixxx {
namespace rekordbox {

/// Writes the collection as rekordbox's `DJ_PLAYLISTS` XML.
class RekordboxXmlExporter {
  public:
    explicit RekordboxXmlExporter(TrackCollectionManager* pTrackCollectionManager);

    bool exportToFile(const QString& path, QString* pError = nullptr) const;
    QString exportToString() const;

  private:
    TrackCollectionManager* const m_pTrackCollectionManager;
};

} // namespace rekordbox
} // namespace mixxx
