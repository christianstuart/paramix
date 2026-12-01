# Paramix Library Management Plan

**Goal:** port rbxport's library-management behavior into Paramix, natively in C++/Qt/QML, while retaining Paramix's existing strengths (crates, Auto DJ, analysis, stems, external-library importers).

**Status:** implementation started. See [Implementation status](#implementation-status) for the current slice.

**Repositories analyzed**

| Repository | Path | Revision | Stack |
|---|---|---|---|
| Paramix | `/Users/christianstuart/Documents/paramix` | `5cb50b6` (`fix/macos-gpu-utilization`) | C++/Qt 6/QML, Mixxx 2.7 fork, SQLite schema revision 42 |
| rbxport | `/Users/christianstuart/Developer/rbxport` | `d0ff75b` (1.10.0) | Tauri 2, React/TypeScript, Rust `rbl-*` crates, SQLCipher |

This is a behavioral and data-model port, not a source transplant. rbxport's React views map to QML; its Rust services map to Paramix C++ services and DAOs.

---

## 1. Locked decisions

1. **Rekordbox-only metadata is in scope.**
   Add label, original artist, remixer, lyricist, mix name, disc number, release date, message, publish, hot-cue auto-load, and file-created date. Database-first writes; audio-file tag writes are opt-in with a per-format capability matrix.

2. **Library switching is restart-based.**
   A library profile is a settings directory containing `mixxxdb.sqlite`. Create/Open/Use Default validates the profile, then relaunches Paramix with `--settings-path`. No hot DB swap.

3. **Backups exclude stems by default.**
   Default backup contains the library DB, configuration, and cover art. Analysis lives in the DB. Stems are excluded unless the user opts in.

4. **Smart rules use rekordbox-compatible XML.**
   Store the rekordbox `SmartList` document in `Playlists.smart_rule`, byte-compatible with rekordbox's `NODE`/`CONDITION` format. The editor is flat (all/any); the parser/writer accepts groups for future compatibility.

5. **USB export in rekordbox format is in scope.**
   Extend the existing `RekordboxExportJob` into a real device workflow: detection, selection, incremental sync, folders, artwork, validation, safe eject.

6. **PRO DJ LINK is feasibility-gated.**
   Plan a spike, then implement only if the browse/load path can be proven. Beat sync is a later, separate gate.

7. **History month grouping is included.**
   Keep years; add month nodes under each year.

8. **Crates remain.**
   rbxport has no crates; Paramix should not remove them.

---

## Implementation status

Updated 2026-12-01. This records the current slice; the phases below remain the
authoritative plan.

**Done**

- Plan moved into the repository at `docs/plans/library-management.md`.
- Schema revision 43: `PlaylistFolders`, `Playlists.folder_id`, indexes.
- Schema revision 44: `Playlists.smart_rule` for rekordbox-compatible SmartList XML.
- `PlaylistFolderDao`: create, rename, delete, lock, parent/descendant queries,
  sibling positions.
- `PlaylistDAO`: folder-aware create, sibling-scoped name lookup, move, position,
  folder playlist queries, smart-rule storage.
- Playlist tree now renders folders and playlists together, recursively, with
  folder icons and folder context actions.
- Folder actions: create, rename, delete (recursive, lock-aware), Sort Items,
  and move by drag/drop (above, below, into).
- History sessions group by year **and month**.
- Automatic database backup before schema upgrades.
- Track-list roles for rating, color, play count, last played, and date added.
- Tag List: hidden playlist, source row, Add to Tag List action, Clear Tag List,
  and a complete add/remove/search/reorder path through `PlaylistTableModel`.
- My Tags:
  - schema revision 45 (`MyTagCategory`, `MyTag`, `TrackMyTag`)
  - category/tag CRUD, 50-tag cap, unique comment-tag names
  - multi-track membership with common-tag intersection
  - `Mixxx.MyTags` QML proxy
  - My Tags dialog from the track context menu, with ticks, add, rename, delete
  - “Add My Tag to the Comments” with rekordbox-compatible comment blocks
  - My Tag conditions in intelligent-playlist rules
- Track filter bar:
  - BPM range, key, rating, color and My Tags
  - compiled to one SQL predicate through the track cache
  - Reset clears the filter and it is disabled over the Auto DJ queue
- Rating and color columns in the main track table.
- Inline cell editing: select a cell, press F2, edit, Enter commits and Escape
  cancels. Writes go through the track proxy so the existing dirty-track save
  path persists them.
- Artwork mode in the browser: a header toggle switches to taller rows with a
  large sleeve in the cover column, and back to compact rows.
- Persistent track Information panel: cover, title, artist, album, album
  artist, composer, genre, grouping, year, track number, key, comment, rating
  and file location, with inline editing through the track proxy.
- Duplicate track finder: Library › Find Duplicates… groups collection tracks
  by title + artist, shows each file path/presence, and can remove every copy
  after the first, per group or across the library.
- Library profiles: a registry of settings directories, a profile manager
  dialog, new-library folder creation, default-library switching, and
  restart-based `--settings-path` relaunch with the old setting removed.
- Library backups: database snapshots via `VACUUM INTO`, config copies, list /
  delete / folder selection, and a pending restore that is applied before the
  database opens on the next launch. Stems are excluded.
- rekordbox XML collection export: `DJ_PLAYLISTS` document with track metadata,
  cue/loop `POSITION_MARK`s, folder/playlist tree, and Library › Export
  Collection as XML…
- rekordbox XML collection import:
  - `DJ_PLAYLISTS`/`COLLECTION`/`TRACK`/`POSITION_MARK` parsing
  - resolves existing files by location, adds files that are on disk but not in
    the collection, and skips missing/non-file locations with reasons
  - imports cues, loops and metadata for newly added tracks
  - recreates folders/playlists and replaces same-named siblings
  - Library › Import Collection from XML… and a summary dialog
- Rekordbox-only metadata (schema revision 46):
  - label, original artist, remixer, lyricist, mix name, disc number, release
    date, message, publish, hot-cue auto-load, file-created
  - stored in `TrackRecord`/`RekordboxTrackMetadata`, read/written by `TrackDAO`
  - edited through `QmlTrackProxy` and the track Information panel
  - exported/imported in XML and written to the USB PDB where the format allows
  - label/originalArtist/remixer/lyricist/mixName/discNumber/releaseDate/message
    are available to intelligent-playlist rules
  - file-created is captured from the file's birth time when a track is added
  - database-first: audio-file tag read/write for these fields is still opt-in
    follow-up work
- Rekordbox USB export:
  - manifest-based incremental sync at `PIONEER/paramix/export.json` with
    stable ids/paths and reuse of unchanged audio/ANLZ files
  - cover-art export to `PIONEER/Artwork/`
  - staged-tree verification before the swap
  - safe eject prompt (`diskutil`/`umount`)
- Rekordbox USB export:
  - nested playlist folders are written to `export.pdb`'s playlist tree
  - selected playlists bring their parent folder chain
  - existing `PIONEER`/`Contents` trees can be replaced through a staged,
    restorable swap
  - the export dialog offers mounted removable volumes alongside Browse
- Missing-file relocation:
  - per-track Relocate… with a file picker
  - Auto Relocate… searches a chosen folder tree by file name
  - relocate-by-location prefix support in the service
  - duplicate-target refusal and missing-state clearing
  - Track menu entries appear through the shared `WTrackMenu` path
  - Library › Missing Files… dialog lists every missing track, with
    Relocate, Auto Relocate, Remove from Collection, Refresh and Close
- Intelligent playlists:
  - `SmartPlaylistRule` parses and writes rbxport/rekordbox `NODE`/`CONDITION` XML.
  - `SmartPlaylistService` evaluates rules over the library and materializes rows.
  - Smart playlists open through a read-only playlist model (metadata edits and
    loading still work; add/remove/reorder is disabled).
  - QML editor for name, all/any, property, operator, value/range, and date units.
  - Create/Edit actions in the playlist tree.
- Tests: playlist folders, smart playlists, My Tags, tag list, the track filter,
  inline editing, relocation, duplicate finding, library profiles, backups,
  XML import/export, rekordbox metadata, the USB export manifest and ejector,
  and rekordbox export — **98 relevant tests** (96 pass in the combined run; two
  known order-sensitive QmlLibraryProxy sidebar tests pass in isolation).

**Next in the plan**

- Shortcut rail and library undo stack (rest of Phase 1).
- Tag read/write for the rekordbox-only metadata fields, and their track-table
  columns (Phase 5). The database model and exports are done.
- Library undo UI (Phase 7). XML collection import is now implemented; its
  replace-prompt and smart-rule reconstruction remain.
- Remaining USB work: OneLibrary `exportLibrary.db`, PDB label/artwork tables,
  optional format conversion, and preserving unmanaged files (Phase 8).
- Gated PRO DJ LINK work (Phase 9).

**Deliberate deviations in this slice**

- Intelligent playlists are materialized when opened, created, or edited rather
  than on every library change. Live refresh on track add/remove is a follow-up;
  the stored XML remains the source of truth.
- Smart rules can reference every property the current schema stores. Label,
  original artist, remixer, mix name, release date, and date created evaluate as
  non-matching until Phase 5 adds those columns. My Tag rules are supported.
- XML import replaces same-named sibling folders/playlists automatically,
  imports metadata only onto newly added tracks, does not write genre (no public
  `Track` setter), collapses multiple memory cues to one main cue, and imports
  smart playlists as ordinary playlists.
- Rekordbox-only metadata is database-first. It is stored, edited, exported to
  XML and mapped into the USB PDB, but it is not yet read from or written to
  audio-file tags. PDB `label_id`/`artwork_id` stay 0 because the writer has no
  label or artwork table.
- USB incremental sync reuses unchanged audio/ANLZ files and keeps ids/paths
  stable, but the final swap still replaces the whole `PIONEER`/`Contents` tree.
  OneLibrary `exportLibrary.db` is deferred (proprietary SQLCipher schema).
- The track filter bar is a compact row, not rekordbox's full chip menu; it
  covers BPM range, key, minimum rating, color and My Tag ids. A chip menu with
  per-value counts is a later refinement.
- The filter bar applies to playlist and collection models that expose the
  filter columns; it is not yet enabled for every external library source.
- USB export still copies the selected tree in full. The manifest-based
  incremental sync, artwork table, OneLibrary database and safe-eject flow from
  Phase 8 remain.
- Folder moves are drag/drop driven; the classic QWidget right-click menu has
  not been extended because the QML tree is the only interface in normal use.

---

## 2. Scope

### In scope

- Collection browsing, columns, inline editing, filters, played/missing states.
- Playlists, nested folders, intelligent/smart playlists, histories, Tag List, My Tags.
- Persistent Information panel, metadata editing, artwork, track actions.
- Missing-file detection, manual/auto relocation, removal.
- Library profiles, backups/restore, XML import/export, duplicate finder, undo/redo.
- Rekordbox-format USB export.
- PRO DJ LINK as a gated follow-on.

### Out of scope

- Replacing Paramix's audio engine, analysis, beatgrid, or stems.
- rbxport's SQLCipher/Rekordbox `master.db` writes.
- AppleScript, updater, crash reporting, cloud services.
- Changing Paramix's existing controller support.

---

## 3. Current-state gap summary

| Area | Paramix today | Work |
|---|---|---|
| Collection table | Columns reorder/hide/resize, sort, search, cover art, drag/drop, context menu | Add inline edit, rating/color/metadata columns, filter bar, artwork mode, played/missing states |
| Playlists | Flat create/rename/delete/duplicate/lock/export/import | Add folders, move, sort items, artwork, smart playlists, duplicate prompt |
| Histories | Year-grouped setlogs, lock/purge/mark played/join | Add month grouping |
| Tag list | Missing | Add hidden-playlist Tag List feature |
| My Tags | Missing | Add tables, service, panel, filters, comments |
| Info | Modal Properties dialog | Add persistent Summary/Info/Artwork panel |
| Missing files | List + purge + source relink | Add per-track relocate, auto relocate, by-location, badge/menu |
| Library lifecycle | Single DB, no backups/profiles/XML/dupes/undo | Add all |
| USB export | One-shot PDB/ANLZ export to a directory, flat playlists, refuses existing tree | Add device sync workflow, folders, artwork, incremental updates, validation |
| PRO DJ LINK | Missing | Feasibility spike first |

Existing reusable pieces:

- `src/library/export/rekordbox/rekordboxpdbwriter.*`
- `src/library/export/rekordbox/rekordboxanlzwriter.*`
- `src/library/export/rekordbox/rekordboxexportjob.*`
- `src/library/export/dlglibraryexport.*`, `libraryexporter.*`
- `src/library/missing_hidden/*`
- `src/library/trackset/{baseplaylistfeature,playlistfeature,setlogfeature}.*`
- `src/library/trackset/crate/*`
- `src/qml/qmlsidebarmodelproxy.*`, `qmllibrarytracklistmodel.*`, `qmltrackmenuproxy.*`
- `res/qml/Library/{Browser,SourceTree,TrackList,TrackMenu}.qml`
- `src/test/qmllibraryproxytest.cpp` and the `MixxxTest`/`LibraryTest` fixtures

---

## 4. Target architecture

```text
QML views (res/qml/Library/*)
        ↓
QML proxies (src/qml/*)
        ↓
Library features, models, services (src/library/**)
        ↓
DAOs + res/schema.xml migrations + filesystem
```

Cross-cutting services:

- `LibraryUndoStack` — every user mutation records one reversible entry.
- `TrackMetadataService` — batch metadata writes, file-tag policy, undo.
- `SmartPlaylistService` — rekordbox XML parse/write and SQL evaluation.
- `MyTagService` — tags, membership, comment block.
- `LibraryRelocator` — per-track relocation and auto-search.
- `LibraryProfileManager` — profile registry and restart switching.
- `LibraryBackupService` — snapshot, archive, restore.
- `RekordboxXmlService` — `DJ_PLAYLISTS` import/export.
- `DuplicateFinder` — title/artist groups.
- `RekordboxUsbExporter` — device sync, PDB/ANLZ/artwork, manifest.
- `LinkSidecarController` — PRO DJ LINK lifecycle (gated).

Threading and safety rules:

- All library writes go through the library DB thread/gateway.
- No schema migration without an automatic pre-migration backup.
- Emit model change signals only after commit.
- Use `dataChanged` for cell edits; avoid full model resets.
- QML never holds raw model pointers across resets.

---

## 5. Schema changes (`res/schema.xml`, revisions 43+)

### 43 — Playlist folders

```sql
CREATE TABLE IF NOT EXISTS PlaylistFolders (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL,
  parent_id INTEGER DEFAULT NULL,
  position INTEGER NOT NULL DEFAULT 0,
  locked INTEGER DEFAULT 0,
  date_created DATETIME,
  date_modified DATETIME
);
ALTER TABLE Playlists ADD COLUMN folder_id INTEGER DEFAULT NULL;
CREATE INDEX IF NOT EXISTS idx_playlists_folder ON Playlists(folder_id);
CREATE INDEX IF NOT EXISTS idx_playlist_folders_parent ON PlaylistFolders(parent_id);
```

`Playlists.position` becomes the sibling order key; folder positions share the same increasing sequence.

### 44 — Smart playlists

```sql
ALTER TABLE Playlists ADD COLUMN smart_rule TEXT DEFAULT NULL;
```

`smart_rule` stores rekordbox's one-line `SmartList` XML. A smart playlist has no `PlaylistTracks` rows; membership is evaluated live.

### 45 — My Tags

```sql
CREATE TABLE IF NOT EXISTS MyTagCategory (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  name TEXT NOT NULL UNIQUE,
  position INTEGER NOT NULL DEFAULT 0
);
CREATE TABLE IF NOT EXISTS MyTag (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  category_id INTEGER NOT NULL REFERENCES MyTagCategory(id),
  name TEXT NOT NULL,
  position INTEGER NOT NULL DEFAULT 0,
  UNIQUE(category_id, name)
);
CREATE TABLE IF NOT EXISTS TrackMyTag (
  track_id INTEGER NOT NULL REFERENCES library(id),
  tag_id INTEGER NOT NULL REFERENCES MyTag(id),
  PRIMARY KEY (track_id, tag_id)
);
CREATE INDEX IF NOT EXISTS idx_track_my_tag_tag ON TrackMyTag(tag_id);
```

### 46 — Rekordbox metadata fields (implemented)

```sql
ALTER TABLE library ADD COLUMN label TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN original_artist TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN remixer TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN lyricist TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN mix_name TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN disc_number TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN release_date TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN message TEXT DEFAULT '';
ALTER TABLE library ADD COLUMN publish INTEGER DEFAULT 0;
ALTER TABLE library ADD COLUMN hotcue_autoload INTEGER DEFAULT 1;
ALTER TABLE library ADD COLUMN file_created DATETIME DEFAULT NULL;
```

### 47 — Playlist artwork (planned)

### 48 — Optional undo journal

If undo survives restarts, add `LibraryUndo(id, created_at, label, payload_json)`. Default plan is in-memory only, matching rbxport; this revision is optional.

Tag List needs no schema: it is a hidden playlist (`PlaylistDAO::HiddenType::PLHT_TAG_LIST`).

---

## 6. Workstreams and phases

Effort is approximate engineer-weeks for one engineer. Phases may overlap after Phase 1.

### Phase 0 — Foundations (1–2 weeks)

- Automatic pre-migration backup in `src/database/mixxxdb.cpp`.
- `LibraryService` write gateway and thread contract.
- Track-list roles in `src/qml/qmllibrarytracklistmodel.*`: rating, color, played, last played, missing, date added, file created.
- QML test pattern and helpers.
- Build/serve decision for backup ZIP (`QZipWriter`, miniz, or libarchive).
- `docs/library-management.md`.

**Exit:** migration backup test passes; new roles visible; build/test green.

### Phase 1 — Playlist tree, folders, histories, shortcuts (3 weeks)

- Revision 43; `PlaylistFolderDao`.
- Extend `PlaylistDAO`: parent-aware create/rename/delete/move, sibling sort, recursive delete/reparent, sibling-unique names.
- Add node kinds to `src/library/treeitem.*` (`Playlist`, `Folder`, `SmartPlaylist`, `HistoryGroup`, `HistorySession`, `TagList`).
- Rework `BasePlaylistFeature`/`PlaylistFeature` to build recursively.
- Extend `QmlSidebarModelProxy` context menus/actions: create folder/smart, rename, delete, move, sort items, artwork, shortcut.
- QML drag/drop move with above/below/into, subtree guard.
- Month nodes under history years in `SetlogFeature`; month lock/purge actions.
- Shortcut list at the foot of `SourceTree.qml`, persisted in config.
- `LibraryUndoStack` foundation; record tree mutations.

**Exit:** nested folders, move/sort/delete, month histories, shortcuts; unit and QML proxy tests.

### Phase 2 — Intelligent playlists (2–3 weeks)

**Storage:** `Playlists.smart_rule` contains rekordbox's XML:

```xml
<NODE Id="123" LogicalOperator="1" AutomaticUpdate="0">
  <CONDITION PropertyName="genre" Operator="8" ValueUnit="" ValueLeft="House" ValueRight=""/>
  <CONDITION PropertyName="bpm" Operator="5" ValueUnit="" ValueLeft="12000" ValueRight="12650"/>
</NODE>
```

- `Id` is the playlist id as a signed 32-bit integer. Insert the playlist, then write the rule with its id (or write a temporary id and update in the same transaction).
- `LogicalOperator` 1 = all, 2 = any.
- Operators and properties match rbxport/rekordbox: `=` `≠` `>` `<` in range, in last, not in last, contains, does not contain, starts with, ends with.
- Values use rekordbox units: BPM x100, rating stars, duration seconds, date `YYYY-MM-DD`, color `ColorID` 0–8, My Tag id, date-unit `day`/`month`.
- Unknown properties/operators are preserved where possible and evaluated as non-matching.
- Export to XML/PDB materializes current membership, as rekordbox does.

Tasks:

- `src/library/smartplaylist/{smartcondition,smartrule,smartplaylistevaluator}.*`.
- Add an additional-filter hook to `BaseSqlTableModel`; share it with the track filter bar.
- `SmartPlaylistTableModel` keyed by playlist id; refresh on library/tag/metadata changes.
- Integrate smart nodes into the tree; no manual adds; live counts.
- `res/qml/Library/SmartPlaylistEditor.qml` and `qmlsmartplaylistproxy.*`.
- Create/edit flows; focus and dropdown stability.

**Exit:** round-trip XML byte-compatible for flat rules; every operator tested; smart list opens/searches/sorts; large-library performance test.

### Phase 3 — Tag List and My Tags (2–3 weeks)

- `PLHT_TAG_LIST` hidden playlist; create/find at startup.
- `TagListFeature` using `PlaylistTableModel`: root node, add/remove/clear/reorder.
- `MyTagDao` + `MyTagService`:
  - category/tag CRUD, 50-tag cap
  - bulk set/clear on selection
  - comment block ` /* Tag / Tag */`, 253/248-char limits, replace first block
- Track menu: Add to Tag List, Remove from Tag List, My Tag panel entry.
- `qmlmytagproxy.*`, `res/qml/Library/MyTagPanel.qml`, right-rail toggle.
- My Tag columns in filter bar and smart-rule values.
- Preference: Add My Tag to Comments.

**Exit:** tags persist, ticks correct across multi-select, comments round-trip, filters and rules work.

### Phase 4 — Track-list parity and filter bar (3–4 weeks)

- Rating/color/label/composer/grouping/album artist/original artist/remixer/lyricist/mix name/disc/release date/last played/date added/file type/sample rate/channels/filename/location columns.
- `EditableCell.qml` editors routed through `TrackMetadataService`.
- `TrackFilterBar.qml` + `TrackFilter`/`filterValues`: BPM with master tolerance, keys, ratings, colors, My Tag columns with AND/OR, reset.
- Played dimming, skip played, continuous play.
- Missing badge and missing menu.
- Artwork mode, preview playback.
- Duplicate-track prompt with Remember choice.
- Renumber Track Order, auto-size column.
- Multi-select, keyboard navigation, drag reorder, external drop, native drag.
- No per-row DB queries.

**Exit:** filter combinations match SQL results; inline edits undoable; visual parity review.

### Phase 5 — Information panel and metadata (4 weeks)

- Revision 47; metadata plumbing through `TrackInfo`/`TrackRecord`, `src/track/taglib/*`, `TrackDao`, `ColumnCache`.
- Enable/replace `__EXTRA_METADATA__` paths; per-format capability matrix for disc, remixer, lyricist, subtitle/mix name, label, original artist, release date.
- `TrackMetadataService`: batch apply, mixed values, lookups, optional key-tag write, one undo entry.
- `qmltrackinfoproxy.*`: details, selection details, lookups, playlists, set field, artwork, reload tags, reset play count, analysis lock, memory-to-hot conversion.
- `res/qml/Library/InfoPanel.qml`: Summary / Info / Artwork tabs; multi-selection behavior; playlist membership links.
- Playlist artwork add/clear; tree/browser display.
- Right rail: My Tag, Information, Sub-Browser.
- Track menu: Show Information, Reload Tag, Reset DJ Play Count, Convert Memory Cues, Analysis Lock.
- Rekordbox-only fields shown/edited where meaningful.

**Exit:** every field writes/reloads; mixed values correct; artwork lifecycle; tag-format regression tests.

### Phase 6 — Missing files and relocation (2–3 weeks)

- `LibraryRelocator`: relocate one/many, auto-search by filename/path, relocate by location, remove missing.
- Preserve track id, cues, beats, analysis, playlists, tags.
- `qmlrelocateproxy.*`, `res/qml/Library/MissingFilesDialog.qml` with sortable columns/select-all/Auto Relocate/Relocate/Delete/OK.
- Missing role + badge + missing menu.
- Preferences for auto-relocate search folders.
- Rescan on open/change.

**Exit:** all relocate paths tested with temp directories; cues/analysis preserved.

### Phase 7 — Library lifecycle, backups, XML, duplicates, undo UI (4–5 weeks)

**Profiles**

- `LibraryProfileManager`: registry JSON in app config; New/Open/Use Default; missing-library startup prompt.
- Validate `mixxxdb.sqlite`, schema version, and writability before switching.
- Relaunch with `--settings-path <profile dir>`; show restart state; never hot-swap.

**Backups**

- Consistent snapshot via `VACUUM INTO` or SQLite backup API.
- Archive DB, config, covers. **Exclude stems by default**; optional include.
- List, date/time, size, progress, delete, restore-after-restart.
- Automatic backup before migrations and before restore.

**XML**

- `DJ_PLAYLISTS` reader/writer; tracks, folders/playlists, cues, metadata.
- Smart playlists exported as their current members, matching rekordbox.
- Reuse existing files on import; same-named list replacement prompt.

**Duplicates**

- Group by folded title + artist; show path, presence, duration; remove selected duplicates.

**Undo/redo**

- `LibraryUndoStack` with 50 entries, labels, coalescing, conflict checks.
- Record playlist/folder create/rename/delete/move/sort, membership/reorder, metadata batch, tags, artwork, relocation, XML replacement.
- Edit menu + Cmd/Ctrl+Z, Shift+Cmd/Ctrl+Z; status messages.
- Refuse undo when rows no longer match expected values.

**Also:** `txt` playlist export and playlist-file import parity.

**Exit:** profile switch, backup/restore, XML round-trip, duplicate cleanup, undo/redo coverage.

### Phase 8 — Rekordbox-format USB export (5–7 weeks)

**Existing assets**

- `RekordboxPdbWriter` writes `PIONEER/rekordbox/export.pdb`.
- `RekordboxAnlzWriter` writes `.DAT`/`.EXT`/`.2EX`.
- `RekordboxExportJob` writes `Contents/` + `PIONEER/`.
- Current limits: flat playlists, refuses existing `PIONEER`/`Contents`, no device detection/sync/eject/artwork/history, QWidget dialog.

**8A. Device discovery and selection**

- Enumerate removable volumes via `QStorageInfo` plus platform-specific fallbacks (macOS DiskArbitration, Windows `GetLogicalDrives`/`GetVolumeInformation`, Linux `/proc/mounts` + `lsblk`).
- Show volume name, mount path, capacity/free space, writable state, existing Paramix/rekordbox export.
- Device name defaults to volume label; editable.
- Warn on non-FAT/exFAT, read-only, or insufficient space.
- QML `ExportDevicePanel.qml`/`UsbExportDialog.qml`; selection of whole library, playlists/folders, crates.

**8B. PDB tree with folders**

- Extend `RekordboxTrackInfo`/`RekordboxPlaylistInfo` to a node model with `id`, `parentId`, `isFolder`, `name`, `sortOrder`.
- Map `PlaylistFolders` + `Playlists.folder_id` into `playlist_tree`; write `playlist_entries` per playlist.
- Smart playlists materialized as static playlists.
- Keep stable ids across syncs using a device manifest; avoid renumbering on every export.

**8C. Incremental sync**

- Manifest under a Paramix-owned path (e.g. `PIONEER/paramix/export.json`) recording device, tracks, playlists, file hashes/sizes/mtimes, app version.
- Plan phases: scan device, diff, copy/update, remove owned stale files, write PDB/ANLZ atomically.
- Never delete unknown files; only files recorded in the manifest.
- Stage PDB/ANLZ in a temp directory and swap; keep a backup of the previous PDB.
- Copy only changed audio; verify size/hash.
- Handle canceled/partial runs and resume.
- Free-space preflight and progress/cancel UI.

**8D. Analysis and artwork**

- Generate missing ANLZ on export from Paramix beats/cues/waveform; honor MP3 timing offset.
- Export track artwork to `PIONEER/Artwork/...` and populate PDB artwork references if the player format requires it; otherwise omit safely.
- Optional file-format conversion for unsupported codecs, reusing `trackexportwizard` patterns; default is copy and report unsupported tracks.

**8E. Compatibility validation**

- Round-trip test: export to a temp directory, parse PDB with an independent reader, compare counts/ids/paths, parse ANLZ section tags.
- Optional test against a FAT32 disk image, as rbxport does.
- Manual hardware check on at least one CDJ/XDJ; record model/firmware.
- Eject: flush, unmount safely; UI says when removable.

**8F. Histories and OneLibrary**

- Export history sessions if the target format/player supports them; otherwise document omission.
- `exportLibrary.db` (OneLibrary/SQLCipher) is optional phase 8F; the PDB Device Library is the mandatory compatible path. Decide after hardware validation.

**Exit:** device detection, selective sync, folders, artwork, incremental updates, cancel/resume, safe eject, validation report.

### Phase 9 — PRO DJ LINK feasibility and implementation (gated)

**9A. Feasibility spike (1–2 weeks) — go/no-go**

Prove the minimum viable source path:

1. Join the network as a rekordbox source (beacon/keep-alive).
2. Serve browse metadata over RemoteDB (TCP 12523 + negotiated port).
3. Serve audio over NFS (mountd + NFSv2 read-only).
4. Load and play a track on a real CDJ/XDJ from Paramix.

Evidence sources:

- rbxport `crates/rbl-prolink`, `rbl-link`, `rbl-dbserver`, `rbl-nfs`, `rbl-fakecdj`.
- `docs/reference/link-testing.md`.
- Paramix's existing ANLZ writer and DB analysis data.

Options:

| Option | Description | Pros | Cons |
|---|---|---|---|
| A. Native C++ port | Port beacon, RemoteDB, NFS to Qt | No new runtime | Large, slow, protocol regressions |
| B. Rust sidecar | Bundle a `paramix-link` binary using rbxport's GPL-compatible crates | Reuses proven protocol code | Adds Rust build/packaging; adapter needed for Paramix DB |
| C. Defer | Ship USB export only | Lowest risk | No LINK |

**Recommendation:** B if the spike passes. The sidecar reads Paramix's SQLite read-only, builds a catalog, and serves browse/load. It must never write the library. Generate ANLZ files into a Paramix-owned cache or serve them on demand.

**9B. Browse and load (6–8 weeks, if go)**

- Sidecar lifecycle controlled from Preferences; bind to a selected interface; local-network only.
- Catalog: all tracks, playlists/folders, histories, search, keys, My Tags, artwork, waveforms, beats, cues.
- NFS read-only file service with path/size correctness.
- Player load, status, and error handling.
- Fake-CDJ integration tests over loopback.
- Hardware matrix: CDJ-3000, XDJ-RX3, XDJ-AZ where available.

**9C. Beat sync / master (4–6 weeks, separate gate)**

- Receive beat/status packets; expose remote decks in Paramix.
- Share master tempo/beat; support beat sync and master delegation.
- Only after browse/load is stable; hardware validation required.

**No-go criteria:** no reliable browse/load on at least one real player, unacceptable packaging complexity, or network behavior that risks the library.

### Phase 10 — Polish and hardening (2 weeks)

- Accessibility, keyboard operation, focus order.
- i18n for every new string.
- Performance: tree rebuild only on structure changes, batched role updates, filter/rule caches.
- Documentation: user guide and `docs/library-management.md`.
- Cross-platform regression: macOS, Windows, Linux.
- USB export hardware matrix and LINK results recorded.

---

## 7. Undo model

`LibraryUndoStack` entries:

- `PlaylistCreation`, `PlaylistRename`, `PlaylistMove`, `PlaylistDeletion`, `PlaylistSort`
- `PlaylistTrackAdd`, `PlaylistTrackRemove`, `PlaylistReorder`
- `TrackEdit` (batch, last-first)
- `TagListEdit`, `MyTagEdit`
- `ArtworkEdit`, `TrackRelocation`
- `XmlImportReplacement`

Rules:

- Record only user edits; imports/scanning/analysis do not record.
- One user action is one entry; typing coalesces by track + field.
- Redo clears on any non-recorded write.
- Undo/redo validates current rows and refuses on conflict.
- 50 entries per session; no persistence unless revision 48 is adopted.

---

## 8. Preferences

Add to the Library preferences page:

- Record play history; history duplicate distance; minimum tracks to keep.
- Add My Tag to Comments.
- Auto-relocate search folders.
- Library profile list and default profile.
- Backup directory and “include stems” (default off).
- Confirm duplicate adds; skip played in continuous play.
- USB export: device name default, include artwork, convert unsupported codecs (default off).
- LINK: enable source, interface selection (Phase 9 only).

---

## 9. Testing

| Area | Tests |
|---|---|
| Schema | Revision 43+; pre-migration backup; upgrade from 42 with data |
| Folders | `playlistfoldertest.cpp`: parent/order/move/sort/recursive delete/name collisions |
| Smart rules | `smartplaylisttest.cpp`: XML round-trip byte-compatible, all properties/operators, SQL vs in-memory, materialized export |
| Tags | `mytagtest.cpp`, `taglisttest.cpp`: caps, comments, multi-select ticks, undo |
| Metadata | Track metadata/taglib per format; new fields; DB/file write policy |
| Relocate | `relocatetest.cpp`: manual/auto/by-location, duplicate refusal, cue/analysis preservation |
| Lifecycle | `librarybackuptest.cpp`, `xmlimportexporttest.cpp`, `duplicatefindertest.cpp`, `libraryprofiletest.cpp` |
| Undo | `libraryundostacktest.cpp`: every command, conflict, coalescing, redo invalidation |
| QML proxies | Extend `src/test/qmllibraryproxytest.cpp` |
| QML UI | Component tests for editor/panel/filter/dialogs |
| USB export | PDB/ANLZ round-trip, folder tree, manifest diff, incremental sync, cancel/resume, temp/FAT image |
| LINK | Fake-CDJ loopback first; real hardware matrix when available |

Run `ctest`, `tools/paramix_verify.sh`, pre-commit formatting/lint, and QML lint where available.

---

## 10. Risks

| Risk | Mitigation |
|---|---|
| Flat-tree assumptions in `BasePlaylistFeature`/`SidebarModel` | Explicit tree node kinds; recursive rebuild; tests before UI |
| `BaseSqlTableModel` filter hook | Phase 2 spike; fallback dedicated smart proxy |
| `__EXTRA_METADATA__` tag regressions | Per-format tests; DB-first writes; opt-in file writes |
| Smart rule XML compatibility drift | Byte-comparison fixtures from rbxport/rekordbox; preserve unknown fields |
| SQLite migrations on real libraries | Additive only; pre-migration backup; upgrade fixtures |
| Undo stale ids | Conflict checks; safe refusal |
| USB sync deleting user files | Ownership manifest; never delete unknown files; staging and rollback |
| USB device quirks | Platform detection, FAT/exFAT checks, free-space preflight, hardware matrix |
| LINK scope explosion | Hard go/no-go; sidecar isolation; browse/load before beat sync |
| Backup ZIP dependency | Phase 0 spike; fallback DB snapshot + directory copy |
| Metadata writes to files | DB-first; explicit opt-in; capability matrix |

---

## 11. Milestones and estimates

| Milestone | Phases | Outcome | Est. |
|---|---|---|---|
| M0 | 0 | Safe foundation, backup, roles, tests | 1–2 wk |
| M1 | 1 | Folder tree, move/sort, month histories, shortcuts | 3 wk |
| M2 | 2–3 | Smart playlists, Tag List, My Tags | 5–6 wk |
| M3 | 4–5 | Browser parity, filter bar, Info panel, metadata | 7–8 wk |
| M4 | 6–7 | Relocate, profiles, backups, XML, duplicates, undo | 6–8 wk |
| M5 | 8 | Rekordbox USB export | 5–7 wk |
| M6 | 9A | LINK feasibility gate | 1–2 wk |
| M7 | 9B–9C | LINK browse/load, optional beat sync | 10–14 wk if go |
| M8 | 10 | Polish, docs, performance, regression | 2 wk |

Core library management: **~24–31 engineer-weeks** (M0–M4, M8).
USB export: **+5–7 engineer-weeks**.
LINK: **+1–2 spike**, then **10–14** if approved.

With two engineers splitting C++/data and QML/UI after Phase 1: core ~12–16 calendar weeks; USB adds ~3–4; LINK is a separate decision.

---

## 12. Definition of done

- Every in-scope rbxport library behavior has a Paramix equivalent or a documented, deliberate divergence.
- Rekordbox-only metadata is stored, edited, and exported.
- Smart rules are rekordbox-compatible XML and evaluate correctly.
- USB export produces a browsable, playable rekordbox-format device, including folder trees and incremental sync.
- PRO DJ LINK has a recorded go/no-go with evidence; if go, browse/load works on at least one real player.
- Undo/redo covers every recorded library mutation.
- Tests, docs, accessibility, and i18n are complete.
- No regressions in existing Paramix features (crates, Auto DJ, analysis, stems, controllers).
