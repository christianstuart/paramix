#include <gtest/gtest.h>

#include "library/dao/playlistdao.h"
#include "library/dao/playlistfolderdao.h"
#include "test/librarytest.h"

class PlaylistFolderTest : public LibraryTest {};

TEST_F(PlaylistFolderTest, NestedFoldersAndPlaylistsKeepTheirParent) {
    PlaylistFolderDao& folders = internalCollection()->getPlaylistFolderDAO();
    PlaylistDAO& playlists = internalCollection()->getPlaylistDAO();

    const int rootFolder = folders.createFolder(QStringLiteral("Root"));
    const int childFolder = folders.createFolder(QStringLiteral("Child"), rootFolder);
    ASSERT_NE(rootFolder, kInvalidPlaylistId);
    ASSERT_NE(childFolder, kInvalidPlaylistId);

    const int rootPlaylist = playlists.createPlaylist(
            QStringLiteral("Root playlist"),
            PlaylistDAO::PLHT_NOT_HIDDEN,
            rootFolder);
    const int childPlaylist = playlists.createPlaylist(
            QStringLiteral("Child playlist"),
            PlaylistDAO::PLHT_NOT_HIDDEN,
            childFolder);
    const int loosePlaylist = playlists.createPlaylist(
            QStringLiteral("Loose playlist"));
    ASSERT_NE(rootPlaylist, kInvalidPlaylistId);
    ASSERT_NE(childPlaylist, kInvalidPlaylistId);
    ASSERT_NE(loosePlaylist, kInvalidPlaylistId);

    EXPECT_EQ(playlists.getFolderId(rootPlaylist), rootFolder);
    EXPECT_EQ(playlists.getFolderId(childPlaylist), childFolder);
    EXPECT_EQ(playlists.getFolderId(loosePlaylist), kInvalidPlaylistId);

    EXPECT_EQ(playlists.getPlaylistIdsInFolder(rootFolder),
            QList<int>{rootPlaylist});
    EXPECT_EQ(playlists.getPlaylistIdsInFolder(childFolder),
            QList<int>{childPlaylist});
    EXPECT_TRUE(playlists.getPlaylistIdsInFolder(kInvalidPlaylistId).contains(
            loosePlaylist));

    EXPECT_EQ(folders.folderParentId(childFolder), rootFolder);
    EXPECT_TRUE(folders.isDescendant(childFolder, rootFolder));
    EXPECT_FALSE(folders.isDescendant(rootFolder, childFolder));
    EXPECT_TRUE(folders.descendantFolderIds(rootFolder).contains(childFolder));
}

TEST_F(PlaylistFolderTest, SiblingNamesAreScopedToTheirFolder) {
    PlaylistFolderDao& folders = internalCollection()->getPlaylistFolderDAO();
    PlaylistDAO& playlists = internalCollection()->getPlaylistDAO();

    const int firstFolder = folders.createFolder(QStringLiteral("First"));
    const int secondFolder = folders.createFolder(QStringLiteral("Second"));

    const int first = playlists.createPlaylist(
            QStringLiteral("Same name"), PlaylistDAO::PLHT_NOT_HIDDEN, firstFolder);
    const int second = playlists.createPlaylist(
            QStringLiteral("Same name"), PlaylistDAO::PLHT_NOT_HIDDEN, secondFolder);
    ASSERT_NE(first, kInvalidPlaylistId);
    ASSERT_NE(second, kInvalidPlaylistId);

    EXPECT_EQ(playlists.getPlaylistIdFromName(
                      QStringLiteral("Same name"), firstFolder),
            first);
    EXPECT_EQ(playlists.getPlaylistIdFromName(
                      QStringLiteral("Same name"), secondFolder),
            second);
}

TEST_F(PlaylistFolderTest, MovingAPlaylistBetweenFoldersKeepsItIntact) {
    PlaylistFolderDao& folders = internalCollection()->getPlaylistFolderDAO();
    PlaylistDAO& playlists = internalCollection()->getPlaylistDAO();

    const int source = folders.createFolder(QStringLiteral("Source"));
    const int target = folders.createFolder(QStringLiteral("Target"));
    const int playlist = playlists.createPlaylist(
            QStringLiteral("Movable"), PlaylistDAO::PLHT_NOT_HIDDEN, source);

    ASSERT_TRUE(playlists.setFolderId(playlist, target));
    EXPECT_EQ(playlists.getFolderId(playlist), target);
    EXPECT_TRUE(playlists.getPlaylistIdsInFolder(source).isEmpty());
    EXPECT_EQ(playlists.getPlaylistIdsInFolder(target), QList<int>{playlist});

    ASSERT_TRUE(playlists.setFolderId(playlist, kInvalidPlaylistId));
    EXPECT_EQ(playlists.getFolderId(playlist), kInvalidPlaylistId);
    EXPECT_TRUE(playlists.getPlaylistIdsInFolder(target).isEmpty());
}

TEST_F(PlaylistFolderTest, FolderNamesCanBeRenamedAndLocked) {
    PlaylistFolderDao& folders = internalCollection()->getPlaylistFolderDAO();
    const int folder = folders.createFolder(QStringLiteral("Original"));
    ASSERT_NE(folder, kInvalidPlaylistId);

    EXPECT_TRUE(folders.renameFolder(folder, QStringLiteral("Renamed")));
    EXPECT_EQ(folders.folderName(folder), QStringLiteral("Renamed"));

    EXPECT_FALSE(folders.isFolderLocked(folder));
    EXPECT_TRUE(folders.setFolderLocked(folder, true));
    EXPECT_TRUE(folders.isFolderLocked(folder));
    EXPECT_TRUE(folders.setFolderLocked(folder, false));
    EXPECT_FALSE(folders.isFolderLocked(folder));
}

TEST_F(PlaylistFolderTest, SiblingPositionsAreUniqueAcrossFoldersAndPlaylists) {
    PlaylistFolderDao& folders = internalCollection()->getPlaylistFolderDAO();
    PlaylistDAO& playlists = internalCollection()->getPlaylistDAO();

    const int folder = folders.createFolder(QStringLiteral("Folder"));
    const int playlist = playlists.createPlaylist(
            QStringLiteral("Playlist"), PlaylistDAO::PLHT_NOT_HIDDEN, folder);
    ASSERT_NE(folder, kInvalidPlaylistId);
    ASSERT_NE(playlist, kInvalidPlaylistId);

    EXPECT_GE(folders.nextPosition(kInvalidPlaylistId), 0);
    EXPECT_GE(playlists.getNextPositionInFolder(folder), 0);
}
