#include "library/taglistfeature.h"

#include <QIcon>
#include <QUrl>

#include "library/dao/playlistdao.h"
#include "library/library.h"
#include "library/playlisttablemodel.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "library/treeitemmodel.h"
#include "moc_taglistfeature.cpp"
#include "util/dnd.h"

TagListFeature::TagListFeature(Library* pLibrary, UserSettingsPointer pConfig)
        : LibraryFeature(pLibrary, pConfig, QStringLiteral("playlist")),
          m_pSidebarModel(make_parented<TreeItemModel>(this)),
          m_pPlaylistTableModel(make_parented<PlaylistTableModel>(this,
                  pLibrary->trackCollectionManager(),
                  "mixxx.db.model.taglist")),
          m_playlistId(kInvalidPlaylistId) {
    m_pSidebarModel->setRootItem(TreeItem::newRoot(this));

    PlaylistDAO& playlistDao =
            pLibrary->trackCollectionManager()->internalCollection()->getPlaylistDAO();
    m_playlistId = playlistDao.getPlaylistIdByHiddenType(
            PlaylistDAO::PLHT_TAG_LIST);
    if (m_playlistId == kInvalidPlaylistId) {
        QString name = tr("Tag List");
        m_playlistId = playlistDao.createUniquePlaylist(
                &name, PlaylistDAO::PLHT_TAG_LIST);
    }
}

QVariant TagListFeature::title() {
    return tr("Tag List");
}

TreeItemModel* TagListFeature::sidebarModel() const {
    return m_pSidebarModel;
}

void TagListFeature::activate() {
    if (m_playlistId == kInvalidPlaylistId) {
        return;
    }
    m_pPlaylistTableModel->selectPlaylist(m_playlistId);
    emit showTrackModel(m_pPlaylistTableModel);
    emit enableCoverArtDisplay(true);
}

bool TagListFeature::dropAccept(const QList<QUrl>& urls, QObject* pSource) {
    const QList<mixxx::FileInfo> fileInfos =
            DragAndDropHelper::supportedTracksFromUrls(urls, false, false);
    const QList<TrackId> trackIds =
            m_pLibrary->trackCollectionManager()->resolveTrackIds(fileInfos, pSource);
    if (trackIds.isEmpty()) {
        return false;
    }
    addTracks(trackIds);
    return true;
}

bool TagListFeature::dragMoveAccept(const QList<QUrl>& urls) {
    return DragAndDropHelper::urlsContainSupportedTrackFiles(urls, false);
}

void TagListFeature::addTracks(const QList<TrackId>& trackIds) {
    if (m_playlistId == kInvalidPlaylistId || trackIds.isEmpty()) {
        return;
    }
    PlaylistDAO& playlistDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->getPlaylistDAO();
    playlistDao.appendTracksToPlaylist(trackIds, m_playlistId);
}

void TagListFeature::clearList() {
    if (m_playlistId == kInvalidPlaylistId) {
        return;
    }
    PlaylistDAO& playlistDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->getPlaylistDAO();
    if (!playlistDao.clearPlaylist(m_playlistId)) {
        return;
    }
    if (m_pPlaylistTableModel->getPlaylist() == m_playlistId) {
        m_pPlaylistTableModel->select();
    }
}
