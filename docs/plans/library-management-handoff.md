# Paramix library-management handoff

Date: 2026-12-01
Repository: `/Users/christianstuart/Documents/paramix`
Baseline commit at handoff: `d1831022e20818728114296eded8271484db0151`
Plan/status document: `docs/plans/library-management.md`

This document is the working handoff for the rbxport-derived library-management
work. The full plan and per-phase status remain in
`docs/plans/library-management.md`; this file records what is implemented, where
the code lives, what was verified, and what remains.

## Important worktree warning

The worktree contains unrelated pre-existing modifications from other work,
including CI/workflow, waveform/stem-detail, and other files. Do not reset,
checkout, or revert the worktree. Only touch files relevant to the task in hand.

The library-management changes are intertwined with several existing files
listed below. Read the current files before editing.

## Verification policy

Do not launch the Paramix UI and kill it for smoke testing. Earlier smoke runs
did that, and the window closing during a library scan looked like a crash. Use
the test binaries and lint instead:

```sh
cd /Users/christianstuart/Documents/paramix
/Users/christianstuart/Library/Python/3.9/lib/python/site-packages/cmake/data/bin/cmake --build build --target mixxx-test -j 8
./build/mixxx-test --gtest_filter='...'

/Users/christianstuart/Documents/paramix/buildenv/mixxx-deps-2.7-x64-osx-1c20f84a/installed/x64-osx-min1100/tools/Qt6/bin/qmllint \
  -I res/qml -I build/qml res/qml/Library/TrackList.qml
```

The QML lint output contains many pre-existing warnings because the generated
`Mixxx` qmltypes file is not present in the source tree. Treat only new syntax,
missing-property, or cannot-assign errors in the files being changed as real.

There is no `cmake` on PATH. Use the absolute path shown above.

## What has been implemented

### 1. Schema migrations

Schema is now revision **46**; `MixxxDb::kRequiredSchemaVersion = 46`.

- Revision 43: `PlaylistFolders` table, `Playlists.folder_id`, indexes.
- Revision 44: `Playlists.smart_rule` (rekordbox SmartList XML).
- Revision 45: `MyTagCategory`, `MyTag`, `TrackMyTag`, default “My Tag”
  category.
- Revision 46: rekordbox-only track metadata columns (`label`,
  `original_artist`, `remixer`, `lyricist`, `mix_name`, `disc_number`,
  `release_date`, `message`, `publish`, `hotcue_autoload`, `file_created`).
- Automatic pre-migration database backup in `src/database/mixxxdb.cpp`.
- Safe pending backup restore applied before the DB pool opens:
  `MixxxDb::applyPendingRestore()` called from `CoreServices::initialize()`.

Key files:
- `res/schema.xml`
- `src/database/mixxxdb.cpp`, `src/database/mixxxdb.h`
- `src/coreservices.cpp`

### 2. Playlist folders and tree

Implemented:
- nested folders with create/rename/delete/lock
- recursive tree rendering with folder icons
- create playlist/folder inside a folder
- Sort Items
- drag/drop move above/below/into another folder, with cycle protection
- folder-aware sibling naming
- history sessions grouped by year **and month**
- playlist tree kind role and QML folder icon

Key files:
- `src/library/dao/playlistfolderdao.{h,cpp}` (new)
- `src/library/dao/playlistdao.{h,cpp}`
- `src/library/trackcollection.{h,cpp}`
- `src/library/trackset/playlistfeature.{h,cpp}`
- `src/library/trackset/baseplaylistfeature.h`
- `src/library/trackset/setlogfeature.cpp`
- `src/library/treeitem.{h,cpp}`
- `src/library/sidebarmodel.{h,cpp}`
- `src/qml/qmlsidebarmodelproxy.{h,cpp}`
- `res/qml/Library/Browser.qml`, `SourceTree.qml`
- `res/images/library/ic_library_folder.svg`, `res/mixxx.qrc`

Not done:
- shortcut rail (planned; not implemented)
- undo for tree mutations
- playlist artwork
- “duplicate tracks” prompt when adding to a playlist

### 3. Intelligent playlists

Implemented:
- rekordbox-compatible `SmartList` XML parser/writer
- SQL evaluator over library columns
- materialization into `PlaylistTracks`
- read-only playlist table model for smart lists
- QML editor with name, all/any, property/operator/value rows, ranges and
  date units
- create/edit actions in the playlist tree
- My Tag rules (`contains` / `does not contain`)

Key files:
- `src/library/smartplaylist/smartplaylistrule.{h,cpp}` (new)
- `src/library/smartplaylist/smartplaylistservice.{h,cpp}` (new)
- `src/library/trackset/playlistfeature.{h,cpp}`
- `src/library/playlisttablemodel.{h,cpp}`
- `res/qml/Library/SmartPlaylistEditor.qml` (new)
- `src/qml/qmlsidebarmodelproxy.{h,cpp}`
- `res/qml/Library/TrackList.qml` (inline editor; unrelated but nearby)

Current limitation:
- smart lists are refreshed on open/create/edit, not after every library change.
- properties needing later metadata columns evaluate as non-matching:
  label, original artist, remixer, mix name, release date, date created.
- editor writes flat all/any rules; nested external groups are flattened on read.

### 4. Tag List

Implemented:
- hidden playlist type `PLHT_TAG_LIST`
- `TagListFeature` source row
- Add to Tag List in the shared track menu
- Clear Tag List from the source-tree menu
- drag/drop onto the Tag List
- normal playlist model search/remove/reorder

Key files:
- `src/library/taglistfeature.{h,cpp}` (new)
- `src/library/dao/playlistdao.{h,cpp}`
- `src/library/library.{h,cpp}`
- `src/widget/wtrackmenu.{h,cpp}`
- `src/qml/qmlsidebarmodelproxy.cpp`

### 5. My Tags

Implemented:
- schema revision 45
- category/tag CRUD, 50-tag cap, unique “My Comment” names
- multi-track membership and common-tag intersection
- `Mixxx.MyTags` QML proxy
- My Tags dialog from the track menu
- tick/untick, add, inline rename, delete
- “Add My Tag to the Comments” with rekordbox comment-block rules
- My Tag conditions in intelligent-playlist rules

Key files:
- `src/library/dao/mytagdao.{h,cpp}` (new)
- `src/library/mytagcomments.{h,cpp}` (new)
- `src/qml/qmlmytagproxy.{h,cpp}` (new)
- `res/qml/Library/MyTagDialog.qml` (new)
- `res/qml/Library/TrackMenu.qml`
- `src/qml/qmllibraryproxy.cpp` (not directly My Tags; nearby)
- `src/qml/qmllibrarytracklistmodel.*` (track IDs for selection)

Current limitation:
- comments are rewritten only from the dialog's selected tracks (per-track
  edit path); the panel path is implemented but no separate right-rail My Tags
  panel exists.

### 6. Track filter bar

Implemented:
- compact filter row above the track table
- BPM range, key, minimum rating, color, My Tags
- clear/reset
- disabled over the Auto DJ queue
- filter is compiled to one SQL predicate and applied through
  `BaseSqlTableModel::setExtraFilter`
- `BaseTrackCache` now passes the extra filter as SQL rather than search text
- playlist temp views expose the filter columns

Key files:
- `res/qml/Library/TrackFilterBar.qml` (new)
- `res/qml/Library.qml`
- `src/qml/qmllibrarytracklistmodel.{h,cpp}`
- `src/library/playlisttablemodel.cpp`
- `src/library/basesqltablemodel.cpp`
- `src/library/basetrackcache.cpp`

Current limitation:
- filtering is not enabled for every external library source.
- filter UI is a compact row, not rekordbox's chip menu with counts.
- dirty-track reconciliation is skipped while an extra filter is active; a
  later select corrects it.

### 7. Track list UI

Implemented:
- rating and color columns
- artwork mode toggle with taller rows and large sleeves
- inline cell editing: F2, Enter commits, Escape cancels
- editable fields: title, artist, album, album artist, composer, grouping,
  comment, year, track number, BPM, key
- persistent track Information panel:
  cover, title, artist, album, album artist, composer, genre, grouping, year,
  track number, key, comment, rating, location
- Info/Artwork toggles in the track-list header

Key files:
- `res/qml/Library/TrackList.qml`
- `res/qml/Library/SourceTree.qml`
- `res/qml/Library/TrackInfoPanel.qml` (new)
- `res/qml/Library.qml`
- `src/qml/qmllibrarytracklistmodel.{h,cpp}`
- `src/qml/qmllibrarytracklistcolumn.h`

Current limitation:
- genre is not inline-editable because `Track` has no public setter; it is
  edited through the track model/properties dialog instead.
- the rekordbox-only fields below are edited in the Info panel and exported,
  but not yet shown as table columns.

### 7a. Rekordbox-only metadata fields

Implemented:
- schema revision 46 adds eleven columns to `library`
- `RekordboxTrackMetadata` stored in `TrackRecord` as its own metadata block,
  so file-tag reimports never clear it
- `Track`, `QmlTrackProxy` and `TrackInfoPanel.qml` expose/edit: label,
  original artist, remixer, lyricist, mix name, disc number, release date,
  message, publish, hot-cue auto-load, file-created
- `TrackDAO` reads/writes every column; file-created is captured from the
  file's birth time when a track is added
- XML export/import round-trips the fields
- USB PDB export writes release date, mix name, disc number and hot-cue
  auto-load
- smart-playlist rules resolve label/originalArtist/remixer/lyricist/mixName/
  discNumber/releaseDate/message to their library columns

Key files:
- `res/schema.xml`, `src/database/mixxxdb.cpp`
- `src/track/rekordboxtrackmetadata.{h,cpp}` (new)
- `src/track/trackrecord.{h,cpp}`, `src/track/track.{h,cpp}`
- `src/library/dao/trackdao.cpp`, `src/library/dao/trackschema.h`
- `src/qml/qmltrackproxy.{h,cpp}`, `res/qml/Library/TrackInfoPanel.qml`
- `src/library/export/rekordbox/rekordboxxmlexporter.cpp`,
  `rekordboxxmlimporter.cpp`
- `src/library/smartplaylist/smartplaylistservice.cpp`
- `src/test/rekordboxmetadatatest.cpp` (new)

Current limitations:
- the fields are database-first; audio-file tag read/write for them is not
  wired yet (per-format opt-in remains)
- the track table does not show them as columns
- PDB `label_id` and `artwork_id` remain 0 because the writer has no label or
  artwork table yet

### 8. Missing files and relocation

Implemented:
- `LibraryRelocator` service:
  - per-track relocation
  - duplicate-target refusal
  - auto-relocate by file name over a folder tree
  - relocate-by-location prefix operation
  - clears `fs_deleted`/`needs_verification` and updates cache
- Track menu actions Relocate… and Auto Relocate…
- Library › Missing Files… dialog:
  - lists missing tracks
  - Relocate, Auto Relocate, Remove from Collection, Refresh, Close
- C++ proxy methods for listing, file/folder pickers, relocation and removal

Key files:
- `src/library/libraryrelocator.{h,cpp}` (new)
- `res/qml/Library/MissingFilesDialog.qml` (new)
- `src/qml/qmllibraryproxy.{h,cpp}`
- `src/widget/wtrackmenu.{h,cpp}`
- `res/qml/Library.qml`, `res/qml/MainMenuBar.qml`,
  `res/qml/ApplicationMenuActions.qml`

### 9. Duplicate finder

Implemented:
- groups collection tracks by folded title + artist
- shows title, artist, file path, presence, duration
- Library › Find Duplicates…
- “Keep first” per group and “Remove all duplicates”
- removal through the normal collection purge path

Key files:
- `src/qml/qmllibraryproxy.{h,cpp}` (`findDuplicates`,
  `removeTracksFromCollection`, `showDuplicates`)
- `res/qml/Library/DuplicateTracksDialog.qml` (new)
- menu wiring.

### 10. Library profiles

Implemented:
- JSON registry of settings directories
- default-library entry
- add profile/folder, duplicate/default rejection
- restart-based switch: removes old `--settings-path`/`--settingsPath`,
  appends selected path, starts a new process, quits current
- Library Profiles dialog with New Library, Open, Use Default, Close

Key files:
- `src/library/libraryprofiles.{h,cpp}` (new)
- `res/qml/Library/LibraryProfilesDialog.qml` (new)
- `src/qml/qmllibraryproxy.{h,cpp}`
- menu wiring.

### 11. Backups and restore

Implemented:
- backup folder default `<settings>/backups`, configurable
- `VACUUM INTO` database snapshot
- copies `mixxx.cfg` and `soundconfig.xml`
- no stems/audio
- list/delete/size/date
- restore stages `mixxxdb.sqlite.restore`
- next launch applies pending restore before DB pool opens and moves the old
  DB aside to `mixxxdb.sqlite.before-restore-<timestamp>`
- Library › Backups… dialog

Key files:
- `src/library/librarybackupmanager.{h,cpp}` (new)
- `src/database/mixxxdb.{h,cpp}` (`applyPendingRestore`)
- `src/coreservices.cpp`
- `res/qml/Library/BackupsDialog.qml` (new)
- `src/qml/qmllibraryproxy.{h,cpp}`
- menu wiring.

Current limitation:
- restore copies the database, not the config files, back.

### 12. XML collection import and export

Implemented export:
- `DJ_PLAYLISTS` export with:
  - collection tracks and metadata
  - cue/loop `POSITION_MARK`s
  - folder/playlist tree
  - rekordbox `file://localhost` locations
- Library › Export Collection as XML…
- native save dialog

Implemented import:
- `RekordboxXmlImporter` mirroring the exporter:
  - parses `DJ_PLAYLISTS`/`COLLECTION`/`TRACK` attributes and
    `POSITION_MARK` children with `QXmlStreamReader`
  - resolves existing files by location and adds files that are on disk but
    not yet in the collection (`addMissingTracks`, default on)
  - applies the document metadata to **newly added** tracks only (title,
    artist, album, key, comment, year, rating, BPM, play count, date added)
  - imports memory/hot cues and loops, deduplicating against existing cues
  - recreates the folder/playlist tree through `PlaylistFolderDao` /
    `PlaylistDAO`
  - replaces same-named sibling folders/playlists by default instead of
    creating duplicates, and reports counts
  - skips non-file locations and files that are not on disk, with reasons
- Library › Import Collection from XML…
- import summary reuses the generic summary dialog
- focused gtests for tree/membership, replacement, cues/metadata, skipped
  files, disabled adding, malformed documents, exporter round-trip, and file
  import

Key files:
- `src/library/export/rekordbox/rekordboxxmlexporter.{h,cpp}` (new)
- `src/library/export/rekordbox/rekordboxxmlimporter.{h,cpp}` (new)
- `src/qml/qmllibraryproxy.{h,cpp}`
- menu wiring.
- `src/test/rekordboxxmltest.cpp` (new)

Current limitations:
- genre is not written from the document because `Track` has no public setter;
  newly added files keep their file-tag genre.
- replacement is automatic; there is no same-name replace prompt yet.
- multiple rekordbox memory cues collapse to one Paramix main cue.
- smart playlists are imported as ordinary playlists (their `smart_rule` is
  not reconstructed from the XML node).

### 13. Rekordbox USB export

Implemented:
- exported `export.pdb` now writes the playlist folder tree
- selected playlists bring their parent folder chain
- existing `PIONEER`/`Contents` can be replaced through a staged, restorable
  swap (`replaceExisting`)
- export dialog lists writable mounted removable volumes
- existing PDB/ANLZ writers/job retained
- **incremental sync manifest** at `PIONEER/paramix/export.json`:
  - records each exported track's source location, stable PDB id, relative
    path, size, modification time and artwork path
  - a re-export reuses unchanged audio and ANLZ files (hard link where the
    filesystem allows it, otherwise a copy) and keeps ids/paths stable
  - `RekordboxExportJob::syncSummary(reused, copied, artwork)` reports it
- **artwork export**: cover art is written to `PIONEER/Artwork/<trackId>.jpg`
  and recorded in the manifest
- **verification pass**: the staged tree is read back (audio size, ANLZ,
  artwork, `export.pdb`) before the swap; a failure leaves the old tree alone
- **safe eject**: after a successful export the dialog offers to eject the
  volume; `RekordboxDeviceEjector` uses `diskutil eject` on macOS and `umount`
  on Linux, and reports unsupported platforms

Key files:
- `src/library/export/rekordbox/rekordboxexportjob.{h,cpp}`
- `src/library/export/rekordbox/rekordboxexportrequest.h`
- `src/library/export/rekordbox/rekordboxexportmanifest.{h,cpp}` (new)
- `src/library/export/rekordbox/rekordboxdeviceejector.{h,cpp}` (new)
- `src/library/export/libraryexporter.cpp`
- `src/library/export/dlglibraryexport.{h,cpp}`
- tests in `src/test/rekordboxexportjobtest.cpp`,
  `src/test/rekordboxexportjobintegrationtest.cpp`,
  `src/test/rekordboxexportmanifesttest.cpp` (new)

Not done:
- OneLibrary / `exportLibrary.db` (proprietary SQLCipher schema; the plan
  labels it optional and defers it to hardware validation)
- PDB label/artwork tables (`label_id`/`artwork_id` stay 0; artwork files are
  still copied)
- optional file-format conversion
- the full replace path still swaps the whole `PIONEER`/`Contents` tree, so
  unmanaged files inside those trees are not preserved

### 14. Tests added/changed

New test files:
- `src/test/playlistfoldertest.cpp`
- `src/test/smartplaylisttest.cpp`
- `src/test/mytagtest.cpp`
- `src/test/mytagcommentstest.cpp`
- `src/test/libraryrelocatortest.cpp`
- `src/test/libraryprofiletest.cpp`
- `src/test/librarybackuptest.cpp`
- `src/test/rekordboxxmltest.cpp` (exporter and importer)
- `src/test/rekordboxmetadatatest.cpp`
- `src/test/rekordboxexportmanifesttest.cpp`

Extended:
- `src/test/qmllibraryproxytest.cpp`
- `src/test/qmllibrarytracklistmodeltest.cpp`
- `src/test/rekordboxexportjobtest.cpp`
- `src/test/rekordboxexportjobintegrationtest.cpp`

Last verified combined run:

```sh
./build/mixxx-test --gtest_filter='RekordboxXmlExporterTest.*:RekordboxXmlImporterTest.*:RekordboxMetadataTest.*:RekordboxExportManifestTest.*:RekordboxDeviceEjectorTest.*:LibraryBackupManagerTest.*:LibraryProfileManagerTest.*:QmlLibraryTrackListModelTest.*:QmlLibraryProxyTest.*:LibraryRelocatorTest.*:RekordboxExport*:MyTagCommentsTest.*:MyTagTest.*:SmartPlaylist*:PlaylistFolderTest.*:SchemaManagerTest.*:TrackDAOTest.*'
```

Result: **98 tests** in the combined run; 96 pass and the two order-sensitive
`QmlLibraryProxyTest` sidebar tests
(`SidebarPlaylistContextMenuEdits`, `SidebarPlaylistMenuActsOnTheClickedChildRow`)
fail only in the combined run and pass in isolation.

Known test flakiness: a couple of `QmlLibraryProxyTest` playlist-context
tests (`SidebarPlaylistContextMenuEdits`,
`SidebarDropsAndImportPlaceTracks`) are order-sensitive in the full suite and
sometimes need to be run alone. They pass in isolation. This predates the
library work but is worth tracking.

Build targets:
- `mixxx-test`
- `mixxx` (executable is `build/Paramix`)

## Remaining work, in priority order

### A. rekordbox XML collection import — implemented in this slice

`RekordboxXmlImporter` is in place with tests; see section 12. Follow-ups:
- same-name replace prompt (replacement is automatic today)
- import rekordbox smart-playlist rules instead of materializing them
- apply document metadata to existing tracks behind an explicit option

### B. Library undo/redo

Not started. This is cross-cutting.

Suggested approach:
- add `LibraryUndoStack` with QUndoStack-like entries
- record: playlist/folder create/rename/delete/move/sort, add/remove/reorder
  tracks, metadata batch edits, My Tag edits, artwork, relocation, XML import
  replacement
- verify rows still match before undo/redo; refuse safely on conflict
- expose Edit › Undo/Redo and labels
- integrate with existing direct writes; do not attempt to make analysis or
  scanner writes undoable

### C. Rekordbox-only metadata fields — implemented in this slice

Schema revision 46 and the database/model/UI/export plumbing are in place; see
section 7a. Follow-ups:
- audio-file tag read/write for the new fields (per format, opt-in)
- table columns for them
- PDB label and artwork tables

### D. Remaining USB export work — mostly implemented in this slice

Incremental manifest sync, artwork files, the verification pass and safe eject
are in place; see section 13. Not done: OneLibrary `exportLibrary.db`, PDB
label/artwork tables, optional format conversion, and preserving unmanaged
files inside the replaced tree.

### E. PRO DJ LINK

Not started. Plan has a feasibility gate:
- spike beacon/RemoteDB/NFS browse and load on at least one real player
- recommended implementation is a Rust sidecar reusing rbxport's
  `rbl-prolink`/`rbl-link`/`rbl-dbserver`/`rbl-nfs` crates
- do not start until the go/no-go spike is approved

### F. Smaller follow-ups

- shortcut rail
- live smart-playlist refresh after library changes
- playlist artwork
- My Tag filter columns polish / count menu
- duplicate-track prompt when adding to playlists
- XML import replace prompt
- backup restore also restoring config if desired
- genre inline editing via a model-level setter

## Useful code entry points

| Area | Start here |
|---|---|
| Schema/migrations | `res/schema.xml`, `src/database/mixxxdb.cpp` |
| Playlist tree | `src/library/trackset/playlistfeature.cpp`, `playlistfolderdao.*` |
| Smart rules | `src/library/smartplaylist/` |
| Tags | `src/library/dao/mytagdao.*`, `src/qml/qmlmytagproxy.*` |
| Missing files | `src/library/libraryrelocator.*` |
| Backups | `src/library/librarybackupmanager.*` |
| Profiles | `src/library/libraryprofiles.*` |
| XML export/import | `src/library/export/rekordbox/rekordboxxmlexporter.*`, `rekordboxxmlimporter.*` |
| Rekordbox metadata | `src/track/rekordboxtrackmetadata.*`, `src/library/dao/trackdao.cpp` |
| USB export | `src/library/export/rekordbox/rekordboxexportjob.*`, `rekordboxexportmanifest.*`, `rekordboxdeviceejector.*` |
| QML library proxy | `src/qml/qmllibraryproxy.*`, `qmlsidebarmodelproxy.*` |
| QML browser | `res/qml/Library/*.qml`, `res/qml/Library.qml` |
| Backups QML | `res/qml/Library/BackupsDialog.qml` |
| Menus | `res/qml/MainMenuBar.qml`, `ApplicationMenuActions.qml` |

## Suggested first steps for the next context

1. Read this file and `docs/plans/library-management.md`.
2. Run the targeted test suite to confirm the baseline.
3. Read the XML exporter and existing import/export helpers before writing the
   importer.
4. Implement XML import behind a menu action and a focused test.
5. Then take undo/redo as a separate, well-tested slice.

Do not run the UI and kill it for testing. Do not reset unrelated worktree
changes.
