#pragma once

#include "library/trackset/tracksettablemodel.h"
#include "util/duration.h"

class PlaylistTableModel final : public TrackSetTableModel {
    Q_OBJECT

  public:
    PlaylistTableModel(QObject* parent,
            TrackCollectionManager* pTrackCollectionManager,
            const char* settingsNamespace,
            bool keepHiddenTracks = false);
    ~PlaylistTableModel() final = default;

    void selectPlaylist(int playlistId = -1 /* kInvalidPlaylistId */);
    int getPlaylist() const {
        return m_iPlaylistId;
    }
    /// Intelligent playlists are materialized by SmartPlaylistService. Their
    /// rows are a cache, so adding and reordering them by hand is disabled.
    void setSmartPlaylist(bool smart) {
        m_smartPlaylist = smart;
    }
    bool isSmartPlaylist() const {
        return m_smartPlaylist;
    }

    bool appendTrack(TrackId trackId);
    void moveTrack(const QModelIndex& sourceIndex, const QModelIndex& destIndex) override;
    void removeTrack(const QModelIndex& index);
    void shuffleTracks(const QModelIndexList& shuffle = QModelIndexList(),
            const QModelIndex& exclude = QModelIndex());
    void orderTracksByCurrPos();

    bool isColumnInternal(int column) final;
    bool isColumnHiddenByDefault(int column) final;
    /// This function should only be used by AUTODJ
    void removeTracks(const QModelIndexList& indices) final;
    /// Returns the number of successful additions.
    int addTracksWithTrackIds(const QModelIndex& index,
            const QList<TrackId>& trackIds,
            int* pOutInsertionPos) final;
    bool isLocked() final;

    /// Get the total duration of all tracks referenced by the given model indices
    mixxx::Duration getTotalDuration(const QModelIndexList& indices);
    const QList<int> getSelectedPositions(const QModelIndexList& indices) const override;

    Capabilities getCapabilities() const final;

    QString modelKey(bool noSearch) const override;

  private slots:
    void playlistsChanged(const QSet<int>& playlistIds);

  signals:
    void firstTrackChanged();

  private:
    void initSortColumnMapping() override;

    int m_iPlaylistId;
    bool m_keepHiddenTracks;
    bool m_smartPlaylist = false;
    QHash<int, QString> m_searchTexts;
};
