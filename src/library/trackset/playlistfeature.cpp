#include "library/trackset/playlistfeature.h"

#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QSqlTableModel>
#include <QtDebug>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "library/dao/playlistfolderdao.h"
#include "library/library.h"
#include "library/smartplaylist/smartplaylistservice.h"
#include "library/parser.h"
#include "library/playlisttablemodel.h"
#include "library/queryutil.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "library/treeitem.h"
#include "moc_playlistfeature.cpp"
#include "sources/soundsourceproxy.h"
#include "util/db/dbconnection.h"
#include "util/dnd.h"
#include "util/duration.h"
#include "widget/wlibrary.h"
#include "widget/wlibrarysidebar.h"
#include "widget/wtracktableview.h"

namespace {

/// Folder ids are stored in the tree as negative payloads so they can never
/// collide with a playlist id or with kInvalidPlaylistId (-1).
constexpr int encodeFolderId(int folderId) {
    return -(folderId + 2);
}

int decodeFolderId(int payload) {
    return -payload - 2;
}

} // namespace

PlaylistFeature::PlaylistFeature(Library* pLibrary, UserSettingsPointer pConfig)
        : BasePlaylistFeature(pLibrary,
                  pConfig,
                  new PlaylistTableModel(nullptr,
                          pLibrary->trackCollectionManager(),
                          "mixxx.db.model.playlist"),
                  QStringLiteral("PLAYLISTHOME"),
                  QStringLiteral("playlist"),
                  QStringLiteral("PlaylistsCountsDurations")) {
    // construct child model
    std::unique_ptr<TreeItem> pRootItem = TreeItem::newRoot(this);
    m_pSidebarModel->setRootItem(std::move(pRootItem));
    m_pSmartPlaylistService = std::make_unique<SmartPlaylistService>(
            pLibrary->trackCollectionManager()->internalCollection());
    m_pSmartPlaylistService->refreshAll();
    constructChildModel(kInvalidPlaylistId);

    m_pShufflePlaylistAction = make_parented<QAction>(tr("Shuffle Playlist"), this);
    connect(m_pShufflePlaylistAction,
            &QAction::triggered,
            this,
            &PlaylistFeature::slotShufflePlaylist);

    m_pOrderByCurrentPosAction = make_parented<QAction>(tr("Adopt current order"), this);
    connect(m_pOrderByCurrentPosAction,
            &QAction::triggered,
            this,
            &PlaylistFeature::slotOrderTracksByCurrentPosition);

    m_pUnlockPlaylistsAction =
            make_parented<QAction>(tr("Unlock all playlists"), this);
    connect(m_pUnlockPlaylistsAction,
            &QAction::triggered,
            this,
            &PlaylistFeature::slotUnlockAllPlaylists);

    m_pDeleteAllUnlockedPlaylistsAction =
            make_parented<QAction>(tr("Delete all unlocked playlists"), this);
    connect(m_pDeleteAllUnlockedPlaylistsAction,
            &QAction::triggered,
            this,
            &PlaylistFeature::slotDeleteAllUnlockedPlaylists);
}

QVariant PlaylistFeature::title() {
    return tr("Playlists");
}

void PlaylistFeature::onRightClick(const QPoint& globalPos) {
    m_lastRightClickedIndex = QModelIndex();
    QMenu menu(m_pSidebarWidget);
    menu.addAction(m_pCreatePlaylistAction);
    menu.addSeparator();
    menu.addAction(m_pUnlockPlaylistsAction);
    menu.addAction(m_pDeleteAllUnlockedPlaylistsAction);
    menu.addSeparator();
    menu.addAction(m_pCreateImportPlaylistAction);
#ifdef __ENGINEPRIME__
    menu.addSeparator();
    menu.addAction(m_pExportAllPlaylistsToEngineAction);
#endif
    menu.exec(globalPos);
}

void PlaylistFeature::onRightClickChild(
        const QPoint& globalPos, const QModelIndex& index) {
    //Save the model index so we can get it in the action slots...
    m_lastRightClickedIndex = index;
    int playlistId = playlistIdFromIndex(index);

    bool locked = m_playlistDao.isPlaylistLocked(playlistId);
    m_pShufflePlaylistAction->setEnabled(!locked);
    m_pOrderByCurrentPosAction->setEnabled(!locked && isChildIndexSelectedInSidebar(index));
    m_pDeletePlaylistAction->setEnabled(!locked);
    m_pRenamePlaylistAction->setEnabled(!locked);
    m_pShufflePlaylistAction->setEnabled(!locked);
    m_pImportPlaylistAction->setEnabled(!locked);

    m_pLockPlaylistAction->setText(locked ? tr("Unlock") : tr("Lock"));

    QMenu menu(m_pSidebarWidget);
    menu.addAction(m_pCreatePlaylistAction);
    menu.addSeparator();
    // TODO If playlist is selected and has more than one track selected
    // show "Shuffle selected tracks", else show "Shuffle playlist"?
    menu.addAction(m_pShufflePlaylistAction);
    menu.addAction(m_pOrderByCurrentPosAction);
    menu.addSeparator();
    menu.addAction(m_pRenamePlaylistAction);
    menu.addAction(m_pDuplicatePlaylistAction);
    menu.addAction(m_pDeletePlaylistAction);
    menu.addAction(m_pLockPlaylistAction);
    menu.addSeparator();
    menu.addAction(m_pAddToAutoDJAction);
    menu.addAction(m_pAddToAutoDJTopAction);
    menu.addAction(m_pAddToAutoDJReplaceAction);
    menu.addSeparator();
    menu.addAction(m_pAnalyzePlaylistAction);
    menu.addSeparator();
    menu.addAction(m_pImportPlaylistAction);
    menu.addAction(m_pExportPlaylistAction);
    menu.addAction(m_pExportTrackFilesAction);
#ifdef __ENGINEPRIME__
    menu.addAction(m_pExportPlaylistToEngineAction);
#endif
    menu.exec(globalPos);
}

bool PlaylistFeature::dropAcceptChild(
        const QModelIndex& index, const QList<QUrl>& urls, QObject* pSource) {
    if (isFolderIndex(index)) {
        // A folder has no track list of its own.
        return false;
    }
    int playlistId = playlistIdFromIndex(index);
    VERIFY_OR_DEBUG_ASSERT(playlistId != kInvalidPlaylistId) {
        return false;
    }
    if (m_playlistDao.isSmartPlaylist(playlistId) ||
            m_playlistDao.isPlaylistLocked(playlistId)) {
        return false;
    }
    // If a track is dropped onto a playlist's name, but the track isn't in the
    // library, then add the track to the library before adding it to the
    // playlist.
    // pSource != nullptr it is a drop from inside Mixxx and indicates all
    // tracks already in the DB
    const QList<mixxx::FileInfo> fileInfos =
            // collect all tracks, accept playlist files
            DragAndDropHelper::supportedTracksFromUrls(urls, false, true);
    const QList<TrackId> trackIds =
            m_pLibrary->trackCollectionManager()->resolveTrackIds(fileInfos, pSource);
    if (trackIds.isEmpty()) {
        return false;
    }

    // Return whether appendTracksToPlaylist succeeded.
    return m_playlistDao.appendTracksToPlaylist(trackIds, playlistId);
}

bool PlaylistFeature::dragMoveAcceptChild(const QModelIndex& index, const QList<QUrl>& urls) {
    if (isFolderIndex(index)) {
        return false;
    }
    int playlistId = playlistIdFromIndex(index);
    if (playlistId == kInvalidPlaylistId) {
        return false;
    }
    if (m_playlistDao.isPlaylistLocked(playlistId) ||
            m_playlistDao.isSmartPlaylist(playlistId)) {
        return false;
    }

    return DragAndDropHelper::urlsContainSupportedTrackFiles(urls, true);
}

QList<BasePlaylistFeature::IdAndLabel> PlaylistFeature::createPlaylistLabels() {
    QSqlDatabase database =
            m_pLibrary->trackCollectionManager()->internalCollection()->database();

    QList<BasePlaylistFeature::IdAndLabel> playlistLabels;
    QString queryString = QStringLiteral(
            "CREATE TEMPORARY VIEW IF NOT EXISTS %1 "
            "AS SELECT "
            "  Playlists.id AS id, "
            "  Playlists.name AS name, "
            "  Playlists.folder_id AS folder_id, "
            "  Playlists.position AS position, "
            "  Playlists.smart_rule AS smart_rule, "
            "  LOWER(Playlists.name) AS sort_name, "
            "  COUNT(case library.mixxx_deleted when 0 then 1 else null end) "
            "    AS count, "
            "  SUM(case library.mixxx_deleted "
            "    when 0 then library.duration else 0 end) AS durationSeconds "
            "FROM Playlists "
            "LEFT JOIN PlaylistTracks "
            "  ON PlaylistTracks.playlist_id = Playlists.id "
            "LEFT JOIN library "
            "  ON PlaylistTracks.track_id = library.id "
            "  WHERE Playlists.hidden = %2 "
            "  GROUP BY Playlists.id")
                                  .arg(m_countsDurationTableName,
                                          QString::number(
                                                  PlaylistDAO::PLHT_NOT_HIDDEN));
    queryString.append(
            mixxx::DbConnection::collateLexicographically(
                    " ORDER BY position, sort_name"));
    QSqlQuery query(database);
    if (!query.exec(queryString)) {
        LOG_FAILED_QUERY(query);
    }

    // Setup the sidebar playlist model
    QSqlTableModel playlistTableModel(this, database);
    playlistTableModel.setTable(m_countsDurationTableName);
    playlistTableModel.select();
    while (playlistTableModel.canFetchMore()) {
        playlistTableModel.fetchMore();
    }
    QSqlRecord record = playlistTableModel.record();
    int nameColumn = record.indexOf("name");
    int idColumn = record.indexOf("id");
    int countColumn = record.indexOf("count");
    int durationColumn = record.indexOf("durationSeconds");
    int folderColumn = record.indexOf("folder_id");
    int positionColumn = record.indexOf("position");
    int smartColumn = record.indexOf("smart_rule");

    for (int row = 0; row < playlistTableModel.rowCount(); ++row) {
        int id =
                playlistTableModel
                        .data(playlistTableModel.index(row, idColumn))
                        .toInt();
        QString name =
                playlistTableModel
                        .data(playlistTableModel.index(row, nameColumn))
                        .toString();
        int count =
                playlistTableModel
                        .data(playlistTableModel.index(row, countColumn))
                        .toInt();
        int duration =
                playlistTableModel
                        .data(playlistTableModel.index(row, durationColumn))
                        .toInt();
        BasePlaylistFeature::IdAndLabel idAndLabel;
        idAndLabel.id = id;
        idAndLabel.label = createPlaylistLabel(name, count, duration);
        const QVariant folder = playlistTableModel.data(
                playlistTableModel.index(row, folderColumn));
        idAndLabel.folderId = folder.isNull() ? kInvalidPlaylistId : folder.toInt();
        idAndLabel.position = playlistTableModel
                                      .data(playlistTableModel.index(row, positionColumn))
                                      .toInt();
        idAndLabel.smart = !playlistTableModel
                                    .data(playlistTableModel.index(row, smartColumn))
                                    .toString()
                                    .trimmed()
                                    .isEmpty();
        playlistLabels.append(idAndLabel);
    }
    return playlistLabels;
}

void PlaylistFeature::slotShufflePlaylist() {
    int playlistId = playlistIdFromIndex(m_lastRightClickedIndex);
    if (playlistId == kInvalidPlaylistId) {
        return;
    }

    if (m_playlistDao.isPlaylistLocked(playlistId)) {
        qDebug() << "Can't shuffle locked playlist" << playlistId
                 << m_playlistDao.getPlaylistName(playlistId);
        return;
    }

    // Shuffle all tracks
    // If the playlist is loaded/visible shuffle only selected tracks
    if (isChildIndexSelectedInSidebar(m_lastRightClickedIndex) &&
            m_pPlaylistTableModel->getPlaylist() == playlistId) {
        QModelIndexList selection;
        if (m_pLibraryWidget) {
            WTrackTableView* view = dynamic_cast<WTrackTableView*>(
                    m_pLibraryWidget->getActiveView());
            if (view != nullptr) {
                selection = view->selectionModel()->selectedIndexes();
            }
        }
        m_pPlaylistTableModel->shuffleTracks(selection);
    } else {
        // Create a temp model so we don't need to select the playlist
        // in the persistent model in order to shuffle it
        std::unique_ptr<PlaylistTableModel> pPlaylistTableModel =
                std::make_unique<PlaylistTableModel>(this,
                        m_pLibrary->trackCollectionManager(),
                        "mixxx.db.model.playlist_shuffle");
        pPlaylistTableModel->selectPlaylist(playlistId);
        pPlaylistTableModel->setSort(
                pPlaylistTableModel->fieldIndex(
                        ColumnCache::COLUMN_PLAYLISTTRACKSTABLE_POSITION),
                Qt::AscendingOrder);
        pPlaylistTableModel->select();

        pPlaylistTableModel->shuffleTracks();
    }
}

void PlaylistFeature::slotOrderTracksByCurrentPosition() {
    int playlistId = playlistIdFromIndex(m_lastRightClickedIndex);
    if (playlistId == kInvalidPlaylistId) {
        return;
    }

    if (m_playlistDao.isPlaylistLocked(playlistId)) {
        qDebug() << "Can't adopt current sorting for locked playlist" << playlistId
                 << m_playlistDao.getPlaylistName(playlistId);
        return;
    }
    // Note(ronso0) I propose to proceed only if the playlist is selected and loaded.
    // without playlist content visible we don't have a preview.
    if (!isChildIndexSelectedInSidebar(m_lastRightClickedIndex)) {
        return;
    }
    m_pPlaylistTableModel->orderTracksByCurrPos();
}

void PlaylistFeature::slotUnlockAllPlaylists() {
    m_playlistDao.setPlaylistsLockedByType(PlaylistDAO::PLHT_NOT_HIDDEN, false);
}

void PlaylistFeature::slotDeleteAllUnlockedPlaylists() {
    // Collect playlists to display the count
    const QList<QPair<int, QString>> playlists =
            m_playlistDao.getUnlockedPlaylists(PlaylistDAO::PLHT_NOT_HIDDEN);
    if (playlists.size() <= 0) {
        return;
    }

    QMessageBox::StandardButton btn = QMessageBox::question(nullptr,
            tr("Confirm Deletion"),
            tr("Do you really want to delete all unlocked playlists?"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
    if (btn != QMessageBox::Yes) {
        return;
    }

    btn = QMessageBox::question(nullptr,
            tr("Confirm Deletion"),
            tr("Deleting %1 unlocked playlists.<br>"
               "This operation can not be undone!")
                    .arg(playlists.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
    if (btn != QMessageBox::Yes) {
        return;
    }

    QStringList ids;
    for (const auto& playlist : std::as_const(playlists)) {
        ids << QString::number(playlist.first);
    }

    m_playlistDao.deleteUnlockedPlaylists(std::move(ids));
}

/// Purpose: When inserting or removing playlists,
/// we require the sidebar model not to reset.
/// This method queries the database and does dynamic insertion
/// @param selectedId entry which should be selected
QModelIndex PlaylistFeature::constructChildModel(int selectedId) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();

    const QList<PlaylistFolder> folders = folderDao.allFolders();
    const QList<IdAndLabel> playlists = createPlaylistLabels();

    std::map<int, std::vector<const PlaylistFolder*>> foldersByParent;
    for (const PlaylistFolder& folder : folders) {
        foldersByParent[folder.parentId].push_back(&folder);
    }
    std::map<int, std::vector<const IdAndLabel*>> playlistsByParent;
    for (const IdAndLabel& playlist : playlists) {
        playlistsByParent[playlist.folderId].push_back(&playlist);
    }

    const QIcon folderIcon(QStringLiteral(":/images/library/ic_library_folder.svg"));
    const QIcon lockedIcon(QStringLiteral(":/images/library/ic_library_locked.svg"));

    struct ChildRef {
        int position;
        bool folder;
        QString name;
        const PlaylistFolder* pFolder;
        const IdAndLabel* pPlaylist;
    };

    std::function<void(TreeItem*, int)> appendChildren =
            [&](TreeItem* pParent, int parentId) {
                std::vector<ChildRef> children;
                const auto folderIt = foldersByParent.find(parentId);
                if (folderIt != foldersByParent.end()) {
                    for (const PlaylistFolder* pFolder : folderIt->second) {
                        children.push_back(ChildRef{pFolder->position,
                                true,
                                pFolder->name,
                                pFolder,
                                nullptr});
                    }
                }
                const auto playlistIt = playlistsByParent.find(parentId);
                if (playlistIt != playlistsByParent.end()) {
                    for (const IdAndLabel* pPlaylist : playlistIt->second) {
                        children.push_back(ChildRef{pPlaylist->position,
                                false,
                                pPlaylist->label,
                                nullptr,
                                pPlaylist});
                    }
                }
                std::sort(children.begin(),
                        children.end(),
                        [](const ChildRef& a, const ChildRef& b) {
                            if (a.position != b.position) {
                                return a.position < b.position;
                            }
                            const int byName = QString::compare(
                                    a.name, b.name, Qt::CaseInsensitive);
                            if (byName != 0) {
                                return byName < 0;
                            }
                            return !a.folder && b.folder;
                        });

                for (const ChildRef& child : children) {
                    if (child.folder) {
                        const PlaylistFolder* pFolder = child.pFolder;
                        auto pItem = std::make_unique<TreeItem>(
                                pFolder->name, encodeFolderId(pFolder->id));
                        pItem->setKind(TreeItem::NodeKind::Folder);
                        pItem->setIcon(pFolder->locked ? lockedIcon : folderIcon);
                        TreeItem* pFolderItem = pItem.get();
                        pParent->insertChild(pParent->childRows(), std::move(pItem));
                        appendChildren(pFolderItem, pFolder->id);
                    } else {
                        const IdAndLabel* pPlaylist = child.pPlaylist;
                        auto pItem = std::make_unique<TreeItem>(
                                pPlaylist->label, pPlaylist->id);
                        pItem->setKind(pPlaylist->smart
                                        ? TreeItem::NodeKind::SmartPlaylist
                                        : TreeItem::NodeKind::Playlist);
                        pItem->setBold(m_playlistIdsOfSelectedTrack.contains(
                                pPlaylist->id));
                        decorateChild(pItem.get(), pPlaylist->id);
                        pParent->insertChild(pParent->childRows(), std::move(pItem));
                    }
                }
            };

    auto pTemporaryRoot = TreeItem::newRoot(this);
    appendChildren(pTemporaryRoot.get(), kInvalidPlaylistId);

    std::vector<std::unique_ptr<TreeItem>> childrenToAdd;
    childrenToAdd.reserve(static_cast<size_t>(pTemporaryRoot->childRows()));
    while (pTemporaryRoot->hasChildren()) {
        childrenToAdd.push_back(pTemporaryRoot->takeChild(0));
    }
    m_pSidebarModel->insertTreeItemRows(std::move(childrenToAdd), 0);

    if (selectedId == kInvalidPlaylistId) {
        return QModelIndex();
    }
    return indexFromPlaylistId(selectedId);
}

void PlaylistFeature::decorateChild(TreeItem* item, int playlistId) {
    if (m_playlistDao.isPlaylistLocked(playlistId)) {
        item->setIcon(
                QIcon(":/images/library/ic_library_locked_tracklist.svg"));
    } else {
        item->setIcon(QIcon());
    }
}

void PlaylistFeature::activateChild(const QModelIndex& index) {
    if (isFolderIndex(index)) {
        // A folder has no track list. Expanding is the view's job.
        return;
    }
    const auto* pItem = static_cast<const TreeItem*>(index.internalPointer());
    const int playlistId = playlistIdFromIndex(index);
    if (pItem != nullptr &&
            pItem->kind() == TreeItem::NodeKind::SmartPlaylist) {
        activateSmartPlaylist(playlistId, index);
        return;
    }
    m_pPlaylistTableModel->setSmartPlaylist(false);
    BasePlaylistFeature::activateChild(index);
}

void PlaylistFeature::activatePlaylist(int playlistId) {
    if (m_playlistDao.isSmartPlaylist(playlistId)) {
        const QModelIndex index = indexFromPlaylistId(playlistId);
        activateSmartPlaylist(playlistId, index);
        return;
    }
    m_pPlaylistTableModel->setSmartPlaylist(false);
    BasePlaylistFeature::activatePlaylist(playlistId);
}

void PlaylistFeature::activateSmartPlaylist(int playlistId,
        const QModelIndex& index) {
    if (playlistId == kInvalidPlaylistId || !m_pSmartPlaylistService) {
        return;
    }
    m_pSmartPlaylistService->refresh(playlistId);
    m_pPlaylistTableModel->setSmartPlaylist(true);
    m_lastClickedIndex = index;
    m_lastRightClickedIndex = QModelIndex();
    emit saveModelState();
    if (m_pPlaylistTableModel->getPlaylist() == playlistId) {
        m_pPlaylistTableModel->select();
    } else {
        m_pPlaylistTableModel->selectPlaylist(playlistId);
    }
    emit showTrackModel(m_pPlaylistTableModel);
    emit enableCoverArtDisplay(true);
    if (index.isValid()) {
        emit featureSelect(this, index);
    }
}

SmartPlaylistService* PlaylistFeature::smartPlaylistService() const {
    return m_pSmartPlaylistService.get();
}

bool PlaylistFeature::isFolderIndex(const QModelIndex& index) const {
    if (!index.isValid() || !index.parent().isValid()) {
        // A feature heading is not a TreeItem in this feature's model.
        return false;
    }
    const auto* pItem = static_cast<const TreeItem*>(index.internalPointer());
    return pItem != nullptr && pItem->kind() == TreeItem::NodeKind::Folder;
}

int PlaylistFeature::folderIdFromIndex(const QModelIndex& index) const {
    if (!isFolderIndex(index)) {
        return kInvalidPlaylistId;
    }
    const auto* pItem = static_cast<const TreeItem*>(index.internalPointer());
    return decodeFolderId(pItem->getData().toInt());
}

QModelIndex PlaylistFeature::indexFromFolderId(int folderId) const {
    const QModelIndexList results = m_pSidebarModel->match(
            m_pSidebarModel->getRootIndex(),
            TreeItemModel::kDataRole,
            QVariant(encodeFolderId(folderId)),
            1,
            Qt::MatchWrap | Qt::MatchExactly | Qt::MatchRecursive);
    return results.isEmpty() ? QModelIndex() : results.front();
}

int PlaylistFeature::parentFolderForIndex(const QModelIndex& index) const {
    if (!index.isValid() || !index.parent().isValid()) {
        return kInvalidPlaylistId;
    }
    if (isFolderIndex(index)) {
        return folderIdFromIndex(index);
    }
    const int playlistId = playlistIdFromIndex(index);
    if (playlistId != kInvalidPlaylistId) {
        return m_playlistDao.getFolderId(playlistId);
    }
    return kInvalidPlaylistId;
}

bool PlaylistFeature::validateSiblingName(const QString& name,
        int folderId,
        int exceptPlaylistId) const {
    if (name.trimmed().isEmpty()) {
        return false;
    }
    const int existing = m_playlistDao.getPlaylistIdFromName(name, folderId);
    if (existing != kInvalidPlaylistId && existing != exceptPlaylistId) {
        return false;
    }
    // A playlist and a folder may not share a name among siblings either.
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    for (const PlaylistFolder& folder : folderDao.foldersInParent(folderId)) {
        if (QString::compare(folder.name, name, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    return true;
}

bool PlaylistFeature::validateSiblingFolderName(const QString& name,
        int parentId,
        int exceptFolderId) const {
    if (name.trimmed().isEmpty()) {
        return false;
    }
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    for (const PlaylistFolder& folder : folderDao.foldersInParent(parentId)) {
        if (folder.id != exceptFolderId &&
                QString::compare(folder.name, name, Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    const int existing = m_playlistDao.getPlaylistIdFromName(name, parentId);
    return existing == kInvalidPlaylistId;
}

QString PlaylistFeature::uniqueSiblingName(const QString& base, int folderId) const {
    if (validateSiblingName(base, folderId)) {
        return base;
    }
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = QStringLiteral("%1 (%2)").arg(base).arg(i);
        if (validateSiblingName(candidate, folderId)) {
            return candidate;
        }
    }
    return base;
}

void PlaylistFeature::rebuildTree() {
    int selectedPlaylistId = kInvalidPlaylistId;
    int selectedFolderId = kInvalidPlaylistId;
    if (isFolderIndex(m_lastClickedIndex)) {
        selectedFolderId = folderIdFromIndex(m_lastClickedIndex);
    } else if (m_lastClickedIndex.isValid()) {
        selectedPlaylistId = playlistIdFromIndex(m_lastClickedIndex);
    }

    clearChildModel();
    constructChildModel(selectedPlaylistId);
    QModelIndex newIndex;
    if (selectedFolderId != kInvalidPlaylistId) {
        newIndex = indexFromFolderId(selectedFolderId);
    }
    if (selectedPlaylistId != kInvalidPlaylistId) {
        newIndex = indexFromPlaylistId(selectedPlaylistId);
    }
    if (newIndex.isValid()) {
        selectAndActivate(newIndex);
    }
}

void PlaylistFeature::createFolder(const QModelIndex& parentIndex) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    const int parentId = parentFolderForIndex(parentIndex);

    bool ok = false;
    const QString name = QInputDialog::getText(nullptr,
            tr("Create New Folder"),
            tr("Enter name for new folder:"),
            QLineEdit::Normal,
            tr("New Folder"),
            &ok)
                                 .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    if (!validateSiblingFolderName(name, parentId)) {
        QMessageBox::warning(nullptr,
                tr("Folder Creation Failed"),
                tr("A folder or playlist by that name already exists here."));
        return;
    }
    const int folderId = folderDao.createFolder(name, parentId);
    if (folderId == kInvalidPlaylistId) {
        return;
    }
    m_lastClickedIndex = QModelIndex();
    rebuildTree();
    const QModelIndex index = indexFromFolderId(folderId);
    if (index.isValid()) {
        m_lastClickedIndex = index;
        selectAndActivate(index);
    }
}

void PlaylistFeature::createPlaylist(const QModelIndex& parentIndex) {
    const int folderId = parentFolderForIndex(parentIndex);

    bool ok = false;
    const QString name = QInputDialog::getText(nullptr,
            tr("Create New Playlist"),
            tr("Enter name for new playlist:"),
            QLineEdit::Normal,
            tr("New Playlist"),
            &ok)
                                 .trimmed();
    if (!ok || name.isEmpty()) {
        return;
    }
    if (!validateSiblingName(name, folderId)) {
        QMessageBox::warning(nullptr,
                tr("Playlist Creation Failed"),
                tr("A folder or playlist by that name already exists here."));
        return;
    }
    const int playlistId =
            m_playlistDao.createPlaylist(name, PlaylistDAO::PLHT_NOT_HIDDEN, folderId);
    if (playlistId == kInvalidPlaylistId) {
        return;
    }
    m_lastClickedIndex = QModelIndex();
    rebuildTree();
    const QModelIndex index = indexFromPlaylistId(playlistId);
    if (index.isValid()) {
        m_lastClickedIndex = index;
        selectAndActivate(index);
    }
}

void PlaylistFeature::renameFolder(const QModelIndex& index) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    const int folderId = folderIdFromIndex(index);
    if (folderId == kInvalidPlaylistId || folderDao.isFolderLocked(folderId)) {
        return;
    }
    const PlaylistFolder folder = folderDao.folder(folderId);
    bool ok = false;
    const QString name = QInputDialog::getText(nullptr,
            tr("Rename Folder"),
            tr("Enter new name for folder:"),
            QLineEdit::Normal,
            folder.name,
            &ok)
                                 .trimmed();
    if (!ok || name.isEmpty() || name == folder.name) {
        return;
    }
    if (!validateSiblingFolderName(name, folder.parentId, folderId)) {
        QMessageBox::warning(nullptr,
                tr("Renaming Folder Failed"),
                tr("A folder or playlist by that name already exists here."));
        return;
    }
    if (folderDao.renameFolder(folderId, name)) {
        m_lastClickedIndex = index;
        rebuildTree();
    }
}

void PlaylistFeature::deleteFolder(const QModelIndex& index) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    const int folderId = folderIdFromIndex(index);
    if (folderId == kInvalidPlaylistId) {
        return;
    }
    const PlaylistFolder folder = folderDao.folder(folderId);
    if (folder.locked) {
        return;
    }

    const QList<int> folderIds = folderDao.descendantFolderIds(folderId);
    for (const int id : folderIds) {
        if (folderDao.isFolderLocked(id)) {
            QMessageBox::warning(nullptr,
                    tr("Delete Folder"),
                    tr("A locked folder inside this folder prevents deletion."));
            return;
        }
    }

    QMessageBox::StandardButton answer = QMessageBox::question(nullptr,
            tr("Delete Folder"),
            tr("Do you really want to delete the folder <b>%1</b> "
               "and every playlist inside it?")
                    .arg(folder.name.toHtmlEscaped()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QStringList playlistIds;
    for (const int id : folderIds) {
        for (const int playlistId : m_playlistDao.getPlaylistIdsInFolder(id)) {
            if (!m_playlistDao.isPlaylistLocked(playlistId)) {
                playlistIds.append(QString::number(playlistId));
            }
        }
    }
    if (!playlistIds.isEmpty()) {
        m_playlistDao.deletePlaylists(playlistIds);
    }

    // Delete the deepest folders first so no child points at a missing parent.
    auto depthOf = [&folderDao](int id) {
        int depth = 0;
        int parent = folderDao.folderParentId(id);
        while (parent != kInvalidPlaylistId && depth < 4096) {
            ++depth;
            parent = folderDao.folderParentId(parent);
        }
        return depth;
    };
    QList<int> ordered = folderIds;
    std::sort(ordered.begin(), ordered.end(), [&](int a, int b) {
        return depthOf(a) > depthOf(b);
    });
    for (const int id : ordered) {
        folderDao.deleteFolder(id);
    }

    m_lastClickedIndex = QModelIndex();
    rebuildTree();
}

void PlaylistFeature::sortFolder(const QModelIndex& index) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();
    const bool root = !index.isValid() || index.internalPointer() == this;
    const int folderId = root ? kInvalidPlaylistId : folderIdFromIndex(index);
    if (!root && folderId == kInvalidPlaylistId) {
        return;
    }
    if (!root && folderDao.isFolderLocked(folderId)) {
        return;
    }

    struct Entry {
        QString name;
        int position;
        bool folder;
        int id;
    };
    QList<Entry> entries;
    for (const PlaylistFolder& folder : folderDao.foldersInParent(folderId)) {
        entries.append(Entry{folder.name, folder.position, true, folder.id});
    }
    for (const int playlistId : m_playlistDao.getPlaylistIdsInFolder(folderId)) {
        entries.append(Entry{m_playlistDao.getPlaylistName(playlistId),
                m_playlistDao.getPlaylistPosition(playlistId),
                false,
                playlistId});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    int position = 0;
    for (const Entry& entry : entries) {
        if (entry.folder) {
            folderDao.setFolderPosition(entry.id, position++);
        } else {
            m_playlistDao.setPlaylistPosition(entry.id, position++);
        }
    }
    m_lastClickedIndex = index;
    rebuildTree();
}

QVariantMap PlaylistFeature::smartPlaylistEditorData(const QModelIndex& index,
        bool creating) const {
    QVariantMap data;
    data.insert(QStringLiteral("creating"), creating);

    if (creating) {
        data.insert(QStringLiteral("name"), tr("New Intelligent Playlist"));
        data.insert(QStringLiteral("logic"), QStringLiteral("all"));
    } else {
        const int playlistId = playlistIdFromIndex(index);
        if (playlistId == kInvalidPlaylistId ||
                !m_playlistDao.isSmartPlaylist(playlistId)) {
            return QVariantMap();
        }
        data.insert(QStringLiteral("playlistId"), playlistId);
        data.insert(QStringLiteral("name"),
                m_playlistDao.getPlaylistName(playlistId));
        bool ok = false;
        const SmartPlaylistRule rule = SmartPlaylistRule::parse(
                m_playlistDao.getSmartRule(playlistId), &ok);
        data.insert(QStringLiteral("logic"),
                ok && rule.logic == SmartPlaylistRule::Logic::Any
                        ? QStringLiteral("any")
                        : QStringLiteral("all"));
    }

    QVariantList conditions;
    if (!creating) {
        const int playlistId = data.value(QStringLiteral("playlistId")).toInt();
        bool ok = false;
        const SmartPlaylistRule rule = SmartPlaylistRule::parse(
                m_playlistDao.getSmartRule(playlistId), &ok);
        if (ok) {
            for (const SmartPlaylistCondition& condition : rule.conditions) {
                QVariantMap row;
                row.insert(QStringLiteral("property"), condition.property);
                row.insert(QStringLiteral("op"), condition.op);
                row.insert(QStringLiteral("left"), condition.left);
                row.insert(QStringLiteral("right"), condition.right);
                row.insert(QStringLiteral("unit"), condition.unit);
                conditions.append(row);
            }
        }
    }
    if (conditions.isEmpty()) {
        QVariantMap row;
        row.insert(QStringLiteral("property"), QStringLiteral("artist"));
        row.insert(QStringLiteral("op"), QStringLiteral("1"));
        row.insert(QStringLiteral("left"), QString());
        row.insert(QStringLiteral("right"), QString());
        row.insert(QStringLiteral("unit"), QString());
        conditions.append(row);
    }
    data.insert(QStringLiteral("conditions"), conditions);
    return data;
}

bool PlaylistFeature::saveSmartPlaylist(const QModelIndex& index,
        bool creating,
        const QString& name,
        const QString& logic,
        const QVariantList& conditions) {
    const QString trimmedName = name.trimmed();
    if (trimmedName.isEmpty()) {
        return false;
    }

    int playlistId = kInvalidPlaylistId;
    if (creating) {
        const int folderId = parentFolderForIndex(index);
        if (!validateSiblingName(trimmedName, folderId)) {
            return false;
        }
        playlistId = m_playlistDao.createPlaylist(
                trimmedName, PlaylistDAO::PLHT_NOT_HIDDEN, folderId);
        if (playlistId == kInvalidPlaylistId) {
            return false;
        }
    } else {
        playlistId = playlistIdFromIndex(index);
        if (playlistId == kInvalidPlaylistId ||
                !m_playlistDao.isSmartPlaylist(playlistId)) {
            return false;
        }
        const int folderId = m_playlistDao.getFolderId(playlistId);
        if (!validateSiblingName(trimmedName, folderId, playlistId)) {
            return false;
        }
        if (m_playlistDao.getPlaylistName(playlistId) != trimmedName) {
            m_playlistDao.renamePlaylist(playlistId, trimmedName);
        }
    }

    SmartPlaylistRule rule;
    rule.logic = logic == QLatin1String("any")
            ? SmartPlaylistRule::Logic::Any
            : SmartPlaylistRule::Logic::All;
    for (const QVariant& value : conditions) {
        const QVariantMap row = value.toMap();
        const QString property = row.value(QStringLiteral("property")).toString();
        const QString op = row.value(QStringLiteral("op")).toString();
        if (property.isEmpty() || op.isEmpty()) {
            continue;
        }
        SmartPlaylistCondition condition;
        condition.property = property;
        condition.op = op;
        condition.left = row.value(QStringLiteral("left")).toString();
        condition.right = row.value(QStringLiteral("right")).toString();
        condition.unit = row.value(QStringLiteral("unit")).toString();
        if ((op == QLatin1String("6") || op == QLatin1String("7")) &&
                condition.unit.isEmpty()) {
            condition.unit = QStringLiteral("day");
        }
        rule.conditions.append(condition);
    }

    if (!m_playlistDao.setSmartRule(playlistId, rule.toXml(playlistId))) {
        return false;
    }
    if (m_pSmartPlaylistService) {
        m_pSmartPlaylistService->refresh(playlistId);
    }

    m_lastClickedIndex = QModelIndex();
    rebuildTree();
    const QModelIndex newIndex = indexFromPlaylistId(playlistId);
    if (newIndex.isValid()) {
        m_lastClickedIndex = newIndex;
        selectAndActivate(newIndex);
    }
    return true;
}

bool PlaylistFeature::moveNode(const QString& payload,
        const QModelIndex& target,
        const QString& edge) {
    PlaylistFolderDao& folderDao =
            m_pLibrary->trackCollectionManager()->internalCollection()->
                    getPlaylistFolderDAO();

    const QStringList sourceParts = payload.split(QLatin1Char(':'));
    if (sourceParts.size() != 2) {
        return false;
    }
    const bool sourceIsFolder = sourceParts.at(0) == QLatin1String("folder");
    bool sourceIdOk = false;
    int sourceId = sourceParts.at(1).toInt(&sourceIdOk);
    if (sourceIsFolder) {
        // The QML tree carries folder ids as their negative encoded payload.
        sourceId = decodeFolderId(sourceId);
    }
    if (!sourceIdOk || sourceId == kInvalidPlaylistId) {
        return false;
    }

    int targetParentId = kInvalidPlaylistId;
    bool targetIsFolder = false;
    int targetSiblingId = kInvalidPlaylistId;
    bool insertAtEnd = false;

    if (!target.isValid() || target.internalPointer() == this) {
        // Dropping on the feature heading means the tree root.
        targetParentId = kInvalidPlaylistId;
        insertAtEnd = true;
    } else if (target.isValid()) {
        const auto* pTarget =
                static_cast<const TreeItem*>(target.internalPointer());
        if (pTarget == nullptr) {
            return false;
        }
        if (pTarget->kind() == TreeItem::NodeKind::Folder) {
            targetIsFolder = true;
            targetSiblingId = decodeFolderId(pTarget->getData().toInt());
            if (edge == QLatin1String("into")) {
                targetParentId = targetSiblingId;
                insertAtEnd = true;
            } else {
                targetParentId = folderDao.folderParentId(targetSiblingId);
            }
        } else {
            targetSiblingId = pTarget->getData().toInt();
            if (targetSiblingId == kInvalidPlaylistId) {
                return false;
            }
            targetParentId = m_playlistDao.getFolderId(targetSiblingId);
            if (edge == QLatin1String("into")) {
                insertAtEnd = true;
            }
        }
    } else {
        return false;
    }

    if (sourceIsFolder && targetParentId != kInvalidPlaylistId &&
            folderDao.isDescendant(targetParentId, sourceId)) {
        return false;
    }
    if (!sourceIsFolder && !targetIsFolder && sourceId == targetSiblingId) {
        return false;
    }

    struct Sibling {
        int position;
        bool folder;
        int id;
        QString name;
    };
    const auto siblings = [&](int parentId) {
        std::vector<Sibling> result;
        for (const PlaylistFolder& folder : folderDao.foldersInParent(parentId)) {
            result.push_back(Sibling{folder.position, true, folder.id, folder.name});
        }
        for (const int playlistId : m_playlistDao.getPlaylistIdsInFolder(parentId)) {
            result.push_back(Sibling{m_playlistDao.getPlaylistPosition(playlistId),
                    false,
                    playlistId,
                    m_playlistDao.getPlaylistName(playlistId)});
        }
        std::sort(result.begin(), result.end(), [](const Sibling& a, const Sibling& b) {
            if (a.position != b.position) {
                return a.position < b.position;
            }
            return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
        });
        return result;
    };

    auto ordered = siblings(targetParentId);
    int insertIndex = static_cast<int>(ordered.size());
    if (!insertAtEnd) {
        int targetIndex = -1;
        int sourceIndex = -1;
        for (size_t i = 0; i < ordered.size(); ++i) {
            const Sibling& sibling = ordered[i];
            if (sibling.folder == targetIsFolder &&
                    sibling.id == targetSiblingId) {
                targetIndex = static_cast<int>(i);
            }
            if (sibling.folder == sourceIsFolder && sibling.id == sourceId) {
                sourceIndex = static_cast<int>(i);
            }
        }
        if (targetIndex < 0) {
            return false;
        }
        insertIndex = edge == QLatin1String("below") ? targetIndex + 1 : targetIndex;
        if (sourceIndex >= 0 && sourceIndex < insertIndex) {
            --insertIndex;
        }
    }

    const int oldParentId = sourceIsFolder
            ? folderDao.folderParentId(sourceId)
            : m_playlistDao.getFolderId(sourceId);

    const bool changed = sourceIsFolder
            ? folderDao.setFolderParent(sourceId, targetParentId)
            : m_playlistDao.setFolderId(sourceId, targetParentId);
    if (!changed) {
        return false;
    }

    // Renumber the old parent without the moved node.
    if (oldParentId != targetParentId) {
        int position = 0;
        for (const Sibling& sibling : siblings(oldParentId)) {
            if (sibling.folder) {
                folderDao.setFolderPosition(sibling.id, position++);
            } else {
                m_playlistDao.setPlaylistPosition(sibling.id, position++);
            }
        }
    }

    // Put the moved node at the requested place in the target parent.
    auto targetOrder = siblings(targetParentId);
    targetOrder.erase(std::remove_if(targetOrder.begin(),
                              targetOrder.end(),
                              [&](const Sibling& sibling) {
                                  return sibling.folder == sourceIsFolder &&
                                          sibling.id == sourceId;
                              }),
            targetOrder.end());
    if (insertAtEnd || insertIndex > static_cast<int>(targetOrder.size())) {
        insertIndex = static_cast<int>(targetOrder.size());
    }
    insertIndex = std::max(0, insertIndex);
    targetOrder.insert(targetOrder.begin() + insertIndex,
            Sibling{0,
                    sourceIsFolder,
                    sourceId,
                    sourceIsFolder ? folderDao.folderName(sourceId)
                                   : m_playlistDao.getPlaylistName(sourceId)});
    for (size_t i = 0; i < targetOrder.size(); ++i) {
        const Sibling& sibling = targetOrder[i];
        if (sibling.folder) {
            folderDao.setFolderPosition(sibling.id, static_cast<int>(i));
        } else {
            m_playlistDao.setPlaylistPosition(sibling.id, static_cast<int>(i));
        }
    }

    m_lastClickedIndex = QModelIndex();
    rebuildTree();
    const QModelIndex movedIndex = sourceIsFolder
            ? indexFromFolderId(sourceId)
            : indexFromPlaylistId(sourceId);
    if (movedIndex.isValid()) {
        m_lastClickedIndex = movedIndex;
        selectAndActivate(movedIndex);
    }
    return true;
}

void PlaylistFeature::updateChildModel(const QSet<int>& playlistIds) {
    if (playlistIds.isEmpty()) {
        return;
    }
    QHash<int, QString> labels;
    for (const IdAndLabel& idAndLabel : createPlaylistLabels()) {
        labels.insert(idAndLabel.id, idAndLabel.label);
    }

    std::function<void(TreeItem*)> walk = [&](TreeItem* pItem) {
        if (pItem == nullptr) {
            return;
        }
        if (pItem->kind() == TreeItem::NodeKind::Playlist ||
                pItem->kind() == TreeItem::NodeKind::SmartPlaylist) {
            bool ok = false;
            const int playlistId = pItem->getData().toInt(&ok);
            if (ok && playlistIds.contains(playlistId)) {
                const auto it = labels.constFind(playlistId);
                if (it != labels.constEnd()) {
                    pItem->setLabel(it.value());
                }
                pItem->setBold(m_playlistIdsOfSelectedTrack.contains(playlistId));
                decorateChild(pItem, playlistId);
            }
        }
        for (TreeItem* pChild : pItem->children()) {
            walk(pChild);
        }
    };
    walk(m_pSidebarModel->getRootItem());
    m_pSidebarModel->triggerRepaint();
}

void PlaylistFeature::slotPlaylistTableChanged(int playlistId) {
    // qDebug() << "PlaylistFeature::slotPlaylistTableChanged() playlistId:" << playlistId;
    enum PlaylistDAO::HiddenType type = m_playlistDao.getHiddenType(playlistId);
    if (type != PlaylistDAO::PLHT_NOT_HIDDEN &&  // not a regular playlist
            type != PlaylistDAO::PLHT_UNKNOWN) { // not a deleted playlist
        return;
    }

    // Store current selection
    int selectedPlaylistId = kInvalidPlaylistId;
    if (isChildIndexSelectedInSidebar(m_lastClickedIndex)) {
        if (playlistId == playlistIdFromIndex(m_lastClickedIndex) &&
                type == PlaylistDAO::PLHT_UNKNOWN) {
            // if the selected playlist was deleted, find a sibling to select
            selectedPlaylistId = getSiblingPlaylistIdOf(m_lastClickedIndex);
        } else {
            // just restore the current selection
            selectedPlaylistId = playlistIdFromIndex(m_lastClickedIndex);
        }
    }

    clearChildModel();
    QModelIndex newIndex = constructChildModel(selectedPlaylistId);
    if (selectedPlaylistId != kInvalidPlaylistId && newIndex.isValid()) {
        // If a child index was selected and we got a new valid index select that.
        // Else (root item was selected or for some reason no index could be created)
        // there's nothing to do: either no child was selected earlier, or the root
        // was selected and will remain selected after the child model was rebuilt.
        selectAndActivate(newIndex);
    }
}

void PlaylistFeature::slotPlaylistContentOrLockChanged(const QSet<int>& playlistIds) {
    // qDebug() << "PlaylistFeature::slotPlaylistContentOrLockChanged() playlistId:" << playlistIds;
    QSet<int> idsToBeUpdated;
    for (const auto playlistId : std::as_const(playlistIds)) {
        if (m_playlistDao.getHiddenType(playlistId) == PlaylistDAO::PLHT_NOT_HIDDEN) {
            idsToBeUpdated.insert(playlistId);
        }
    }
    // Update the playlists set to allow toggling bold correctly after
    // tracks have been dropped on sidebar items
    m_playlistDao.getPlaylistsTrackIsIn(m_selectedTrackId, &m_playlistIdsOfSelectedTrack);
    updateChildModel(idsToBeUpdated);
}

void PlaylistFeature::slotPlaylistTableRenamed(int playlistId, const QString& newName) {
    Q_UNUSED(newName);
    // qDebug() << "PlaylistFeature::slotPlaylistTableRenamed() playlistId:" << playlistId;
    if (m_playlistDao.getHiddenType(playlistId) == PlaylistDAO::PLHT_NOT_HIDDEN) {
        // Maybe we need to re-sort the sidebar items, so call slotPlaylistTableChanged()
        // in order to rebuild the model, not just updateChildModel()
        slotPlaylistTableChanged(playlistId);
    }
}

QString PlaylistFeature::getRootViewHtml() const {
    QString playlistsTitle = tr("Playlists");
    QString playlistsSummary =
            tr("Playlists are ordered lists of tracks that allow you to plan "
               "your DJ sets.");
    QString playlistsSummary2 =
            tr("Some DJs construct playlists before they perform live, but "
               "others prefer to build them on-the-fly.");
    QString playlistsSummary3 =
            tr("When using a playlist during a live DJ set, remember to always "
               "pay close attention to how your audience reacts to the music "
               "you've chosen to play.");
    QString playlistsSummary4 =
            tr("It may be necessary to skip some tracks in your prepared "
               "playlist or add some different tracks in order to maintain the "
               "energy of your audience.");
    QString createPlaylistLink = tr("Create New Playlist");

    QString html;
    html.append(QStringLiteral("<h2>%1</h2>").arg(playlistsTitle));
    html.append(QStringLiteral("<p>%1</p>").arg(playlistsSummary));
    html.append(QStringLiteral("<p>%1</p>").arg(playlistsSummary2));
    html.append(QStringLiteral("<p>%1<br>%2</p>").arg(playlistsSummary3, playlistsSummary4));
    html.append(QStringLiteral("<a style=\"color:#0496FF;\" href=\"create\">%1</a>")
                        .arg(createPlaylistLink));
    return html;
}
