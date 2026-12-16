# Game library records

The game library is the "My Games" backing store: one JSON document per package
under a library directory. It records what APK inspection found and what has
been tested, so the desktop UI can list games without re-reading APKs on every
start.

Adding an APK to the library is **not** an install and **not** a compatibility
claim. Nothing in this layer talks to Android, and no record says an app is
installed. Installation remains blocked on the guest transport (issue #10 and
`docs/apk-install.md`).

## File layout

```
GameProfiles\<package_id>.json
.library.lock
```

`<package_id>` must pass `is_package_id()` (`com.example.game`): dot-separated
segments of letters, digits and `_`, at most 200 characters. A package id that
is not a safe file name is rejected rather than sanitised, so a crafted id can
never escape the directory.

The store takes an exclusive OS lock on `.library.lock` for its lifetime, like
`InstanceConfigStore` (ADR 0009). A second store on the same directory is
refused. Files are written through `core::write_file_atomically()`, which writes
a flushed temporary file next to the target and renames it into place; a failed
save leaves the previous record untouched.

## Entry format (schema 1)

```json
{
  "schema_version": 1,
  "package_id": "com.example.game",
  "display_name": "Example Game",
  "version_name": "1.2.3",
  "version_code": 42,
  "min_sdk": 24,
  "target_sdk": 35,
  "abi": "x86_64",
  "has_native_code": true,
  "source_apk": "C:\\Games\\example.apk",
  "source_bytes": 123456789,
  "added_at_utc": "2026-12-08T00:00:00Z",
  "compatibility": "unverified",
  "last_tested_version": "",
  "known_issues": []
}
```

- `display_name` is the application label. Inspection resolves a `@string/...`
  label from `resources.arsc` when possible; it is empty when the label is
  absent or unresolved. The UI falls back to `package_id`; the store never
  invents a name.
- `abi` is the native ABI directory seen in the APK, not a guarantee that the
  game runs. Empty means no native libraries or an unknown ABI.
- `source_apk` and `source_bytes` describe the file the user picked. They are
  informational and are not re-validated at launch.
- `added_at_utc` is supplied by the caller as an ISO-8601 string. The library
  layer has no clock.
- `compatibility` is one of `unverified`, `tested`, `partially_tested` or
  `incompatible`, the same vocabulary as `GameProfile`. It defaults to
  `unverified`.
- Unknown JSON fields are ignored; a higher `schema_version` is reported as
  `NewerSchema` rather than misread.

## Reading and writing

`GameLibraryStore` exposes:

- `open(directory)` — creates the directory, takes the writer lock.
- `path_for(package_id)` — empty for an unsafe id.
- `load(package_id)` — `NotFound`, `Loaded`, `Invalid` or `NewerSchema`. A file
  whose `package_id` disagrees with its name is rejected.
- `list(listing)` — reads every `*.json` file, sorted by display name then
  package id. A corrupt file is skipped and described in `problems`, so one bad
  record never hides the rest. Dotfiles, the lock file and non-JSON files are
  ignored.
- `save(entry)` — validates, serialises and replaces the record atomically.
- `remove(package_id)` — deleting a missing record is not an error.

`validate()` rejects an unsafe package id, a negative `versionCode` and
non-positive SDK levels. It warns when native code was seen but no ABI was
recorded, when a `Tested` entry has no tested VelDroid version, and when an
`Incompatible` entry lists no reason.

## Building a record from an APK

`library_entry_from_inspection(inspection, source_apk, source_bytes,
added_at_utc)` maps an `ApkInspection` from `veldroid_packages` to an entry. It:

- copies the package id, `versionCode`, `versionName` and numeric min/target SDK;
- records `x86_64` when present, otherwise the first native ABI, and sets
  `has_native_code` from the inspection;
- copies the application label to `display_name` (inspection resolves a
  `@string/...` label from `resources.arsc` when possible), leaves it empty for
  an unresolved resource reference, and keeps `compatibility` at `unverified`;
- refuses a failed inspection, a missing or unparseable manifest (there is no
  package id to key the record), a split part, and a split bundle.

The caller supplies the source path, byte count and timestamp. The library layer
never reads the clock or re-opens the APK.

`add_apk_to_library(store, apk_path, added_at_utc)` is the one call that does the
whole host-side add: it checks that the path is a regular file, records its real
size, runs `inspect_apk_file()`, converts the result and saves the record. It
returns the inspection warnings even on failure and leaves the library unchanged
when any step fails. The source path is stored as UTF-8.

## Desktop integration

`apps/desktop/src/library_controller.cpp` binds the store to the My Games page.
It owns one `GameLibraryStore` under
`%APPDATA%\VelDroid\VelDroid\GameProfiles`, re-reads every record after a change
and turns each entry into a flat map for QML (`packageId`, `name`,
`versionName`, `abi`, `hasNativeCode`, `compatibility` and a display label).

- `addApk(url)` inspects a local APK through `add_apk_to_library()` and returns a
  map with `ok`, `error`, `warnings` and, on success, `name`/`packageId`, so a
  refusal is explained rather than swallowed. The button says "Add APK", not
  "Install", for the reason above.
- `removeGame(packageId)` deletes the record only. The APK and any guest package
  are untouched.
- A record that cannot be read is listed under "These records were skipped" and
  does not hide the other entries.
- If the library directory cannot be opened or is locked by another process, the
  page says so and disables adding instead of pretending the library is empty.

Inspection runs synchronously on the UI thread, so a very large APK briefly
freezes the window. That is a known limit of this increment and not a claim that
adding is fast.

## Limits

- No install transport, progress, cancellation or rollback. The page writes a
  record; it does not install, launch or delete an APK.
- No worker thread: inspection blocks the UI while it runs.
- No signature verification and no real-APK corpus. Inspection resolves manifest
  `@string/...` references only when `resources.arsc` contains a usable
  `TYPE_STRING` entry; otherwise the field stays empty and a warning is recorded.
  The fields otherwise come from `inspect_apk_file()` with the same gaps
  described in `docs/apk-install.md`.
- No clock in the library layer: the controller supplies the ISO-8601 timestamp.
- No file locking beyond the writer lock; callers serialise access.
- Duplicate package ids cannot occur because the file name is the package id.
