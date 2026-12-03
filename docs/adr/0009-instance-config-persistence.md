# ADR 0009 — Instance configuration persistence

**Status:** Accepted · **Date:** 2026-12-03

## Context

`InstanceConfig` has been a validated, versioned JSON document since ADR 0003,
but nothing ever wrote it to disk. Issue #9 requires safe persistence before the
service or first-run wizard can remember an instance.

A configuration file is not a log: a half-written file must never become the
instance the user opens. The same data can also be opened by two processes (for
example a stray second launch), and two writers racing would silently lose one
edit.

## Decision

### Layout

- Each instance is one file: `<user-data>/instances/<id>.json`.
- `id` is restricted to `[a-z0-9-]`, 1–48 characters, not starting with a dash.
  `make_instance_id` already produces this shape; `validate` now rejects
  anything else with `config.id.unsafe`, and the store refuses to build a path
  from an unsafe id. A crafted id cannot escape the instance directory.
- One directory per user-data root. Files are not mixed with binaries
  (PRD 10.1).

### Writing

1. Validate. Only errors block a save; warnings (for example an unusual FPS
   target) are allowed and remain visible to the caller.
2. Serialise the full document to a temporary file **in the same directory**,
   so the rename cannot cross a volume.
3. Flush the bytes to disk (`FlushFileBuffers` on Windows, `fsync` on POSIX)
   before the file becomes visible under its final name.
4. Replace atomically: `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)` on
   Windows, `rename` plus a directory `fsync` on POSIX.
5. On any failure, remove the temporary file and leave the previous
   configuration untouched.

### Single writer

- The store takes an **OS advisory lock** on `<directory>/.writer.lock` for its
  lifetime: `LockFileEx` with `LOCKFILE_FAIL_IMMEDIATELY` on Windows,
  `flock(LOCK_EX | LOCK_NB)` on POSIX.
- Because the lock belongs to the open handle, a crashed or killed process
  releases it automatically. There is no stale lock file to clean up by hand,
  which a "create a lock file" scheme would require.
- A second `open()` on the same directory fails with a clear message instead of
  blocking forever.

### Reading

- Missing file → `NotFound`, not an error string. This is the normal first-run
  case.
- Corrupt JSON, unsafe id or an id that disagrees with the file name → `Invalid`
  with a diagnosis.
- A document with a **higher** `schema_version` → `NewerSchema`, a distinct
  state so the UI can say "this instance was written by a newer VelDroid"
  rather than "corrupt file".
- A document with no `id` takes the file name as its id. Any other missing field
  keeps the safe default from `InstanceConfig`.
- `Loaded` does not imply the values are valid; callers still run `validate` so
  a hand-edited number can be corrected instead of making the file unreadable.

### Migrations

- Schema 1 is the first persisted schema, so the migration table is currently
  empty. There are no historical versions to invent.
- When `kSchemaVersion` is bumped, the same change must add a migration step and
  tests that load a document from every older version. A newer document is
  never silently reinterpreted.

## Why not the alternatives

| Option | Why it was rejected |
| --- | --- |
| Write directly over the file | A crash or full disk leaves a truncated document; the user loses the instance |
| One JSON file for all instances | One corruption loses every instance; unnecessary write contention |
| Windows registry | Opaque to users, hard to back up, no portable tests |
| SQLite | A large dependency for a few kilobytes of settings; migrations would still be ours |
| A lock file that must be deleted | Leaves a permanent lock after a crash; needs heuristics and manual recovery |
| `std::ofstream` + `std::filesystem::rename` only | No flush ordering guarantee, and Windows rename semantics vary; explicit platform calls are honest and testable |

## Consequences

- Only one process may write a data directory at a time. The privileged service
  owns the store; the Qt UI must go through the service rather than writing
  configuration itself. This matches the planned IPC boundary.
- Atomic rename protects against torn writes, not against disk or filesystem
  corruption. Backup/restore is a separate feature.
- Instance ids are now a stricter contract. Existing documents with uppercase or
  punctuation ids will fail validation; migration or renaming is a deliberate
  user-visible action, not an automatic rewrite.
- Tests use the real filesystem under the OS temp directory, including a second
  writer and a newer-schema file, so the guarantees are exercised rather than
  mocked.

## Open items

- The exact user-data root (PRD 10.1) is chosen with the installer work (M7).
- Backup, export and "reset instance" flows.
- The first real migration, when schema 2 is justified by a field that cannot
  take a default.
