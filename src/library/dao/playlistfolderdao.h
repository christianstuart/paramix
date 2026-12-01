#pragma once

#include <QList>
#include <QString>

#include "library/dao/dao.h"
#include "library/dao/playlistdao.h"

/// One folder in the playlist tree.
struct PlaylistFolder {
    int id = kInvalidPlaylistId;
    QString name;
    int parentId = kInvalidPlaylistId;
    int position = 0;
    bool locked = false;
};

/// Stores the folder nodes of the playlist tree.
///
/// Playlists themselves stay in the existing `Playlists` table and point at a
/// folder with `Playlists.folder_id`. A folder never has tracks of its own.
class PlaylistFolderDao final : public DAO {
  public:
    PlaylistFolderDao() = default;

    int createFolder(const QString& name, int parentId = kInvalidPlaylistId);
    bool renameFolder(int folderId, const QString& name);
    bool deleteFolder(int folderId);
    /// Moves a folder below another folder (kInvalidPlaylistId is the root).
    bool setFolderParent(int folderId, int parentId);

    bool setFolderLocked(int folderId, bool locked);
    bool isFolderLocked(int folderId) const;
    bool folderExists(int folderId) const;

    QString folderName(int folderId) const;
    int folderParentId(int folderId) const;
    PlaylistFolder folder(int folderId) const;

    /// Direct children of `parentId`; `kInvalidPlaylistId` is the root.
    QList<PlaylistFolder> foldersInParent(int parentId) const;
    QList<PlaylistFolder> allFolders() const;

    /// `folderId` and every folder below it. The order is not significant.
    QList<int> descendantFolderIds(int folderId) const;

    /// True when `folderId` is `ancestorId` or sits below it.
    bool isDescendant(int folderId, int ancestorId) const;

    /// The next free sibling position under `parentId`, considering both
    /// folders and playlists so the two kinds keep one order.
    int nextPosition(int parentId) const;
    bool setFolderPosition(int folderId, int position);
};
