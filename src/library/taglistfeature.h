#pragma once

#include <QList>
#include <QUrl>
#include <QVariant>

#include "library/libraryfeature.h"
#include "track/trackid.h"
#include "util/parented_ptr.h"

class PlaylistTableModel;
class TreeItemModel;

/// rekordbox's Tag List: one temporary playlist that the track menu fills.
///
/// It is stored as a hidden playlist so the existing PlaylistTableModel,
/// removal, search and reorder paths keep working. The list is deliberately
/// not part of the playlist tree.
class TagListFeature final : public LibraryFeature {
    Q_OBJECT

  public:
    TagListFeature(Library* pLibrary, UserSettingsPointer pConfig);
    ~TagListFeature() override = default;

    QVariant title() override;
    TreeItemModel* sidebarModel() const override;
    bool hasTrackTable() override {
        return true;
    }

    bool dropAccept(const QList<QUrl>& urls, QObject* pSource) override;
    bool dragMoveAccept(const QList<QUrl>& urls) override;

    int playlistId() const {
        return m_playlistId;
    }
    void addTracks(const QList<TrackId>& trackIds);
    void clearList();

  public slots:
    void activate() override;

  private:
    parented_ptr<TreeItemModel> m_pSidebarModel;
    parented_ptr<PlaylistTableModel> m_pPlaylistTableModel;
    int m_playlistId;
};
