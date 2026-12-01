#pragma once

#include <QModelIndex>
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "library/smartplaylist/smartplaylistrule.h"
#include "library/trackset/baseplaylistfeature.h"
#include "preferences/usersettings.h"
#include "util/parented_ptr.h"

class SmartPlaylistService;
class TreeItem;
class QPoint;

class PlaylistFeature : public BasePlaylistFeature {
    Q_OBJECT

  public:
    PlaylistFeature(
            Library* pLibrary,
            UserSettingsPointer pConfig);
    ~PlaylistFeature() override = default;

    QVariant title() override;

    bool dropAcceptChild(const QModelIndex& index,
            const QList<QUrl>& urls,
            QObject* pSource) override;
    bool dragMoveAcceptChild(const QModelIndex& index, const QList<QUrl>& urls) override;
    void activateChild(const QModelIndex& index) override;

    /// True when `index` points at a playlist folder rather than a playlist.
    bool isFolderIndex(const QModelIndex& index) const;
    /// The folder id behind `index`, or kInvalidPlaylistId.
    int folderIdFromIndex(const QModelIndex& index) const;

    // Folder actions, shared by the QML sidebar and the classic menu.
    void createFolder(const QModelIndex& parentIndex = QModelIndex());
    void renameFolder(const QModelIndex& index);
    void deleteFolder(const QModelIndex& index);
    void sortFolder(const QModelIndex& index);
    void createPlaylist(const QModelIndex& parentIndex);

    /// Moves a dragged node (`playlist:<id>` or `folder:<id>`) relative to
    /// `target`: `into` a folder, or `above`/`below` a sibling. Returns true
    /// when something moved.
    bool moveNode(const QString& payload,
            const QModelIndex& target,
            const QString& edge);

    /// Data for the QML intelligent-playlist editor. `creating` means `index`
    /// is the parent (feature heading or folder); otherwise it is the
    /// intelligent playlist being edited.
    QVariantMap smartPlaylistEditorData(const QModelIndex& index, bool creating) const;
    /// Saves the editor's name/logic/conditions. Returns false when the name
    /// is not a valid sibling name or the rule cannot be stored.
    bool saveSmartPlaylist(const QModelIndex& index,
            bool creating,
            const QString& name,
            const QString& logic,
            const QVariantList& conditions);

    void activatePlaylist(int playlistId) override;

  public slots:
    void onRightClick(const QPoint& globalPos) override;
    void onRightClickChild(const QPoint& globalPos, const QModelIndex& index) override;

  private slots:
    void slotPlaylistTableChanged(int playlistId) override;
    void slotPlaylistContentOrLockChanged(const QSet<int>& playlistIds) override;
    void slotPlaylistTableRenamed(int playlistId, const QString& newName) override;
    void slotShufflePlaylist();
    void slotOrderTracksByCurrentPosition();
    void slotUnlockAllPlaylists();
    void slotDeleteAllUnlockedPlaylists();

  protected:
    void decorateChild(TreeItem* pChild, int playlistId) override;
    void updateChildModel(const QSet<int>& playlistIds) override;
    QList<IdAndLabel> createPlaylistLabels();
    QModelIndex constructChildModel(int selectedId);

  private:
    QString getRootViewHtml() const override;

    /// Rebuilds the whole tree and restores the clicked/selected node.
    void rebuildTree();
    /// The folder that "create" actions opened from `index` should use.
    int parentFolderForIndex(const QModelIndex& index) const;
    /// The index of the folder with `folderId`.
    QModelIndex indexFromFolderId(int folderId) const;
    /// A sibling-unique name below `folderId`, based on `base`.
    QString uniqueSiblingName(const QString& base, int folderId) const;
    bool validateSiblingName(const QString& name, int folderId, int exceptPlaylistId = kInvalidPlaylistId) const;
    bool validateSiblingFolderName(const QString& name, int parentId, int exceptFolderId = kInvalidPlaylistId) const;

    SmartPlaylistService* smartPlaylistService() const;
    void activateSmartPlaylist(int playlistId, const QModelIndex& index);

    mutable std::unique_ptr<SmartPlaylistService> m_pSmartPlaylistService;

    parented_ptr<QAction> m_pShufflePlaylistAction;
    parented_ptr<QAction> m_pOrderByCurrentPosAction;
    parented_ptr<QAction> m_pUnlockPlaylistsAction;
    parented_ptr<QAction> m_pDeleteAllUnlockedPlaylistsAction;
};
