# ADR 0010 — Structured logging, diagnostics and support bundles

**Status:** Accepted · **Date:** 2026-12-04

## Context

PRD 6.14 requires usable diagnostics, and retrofitting logging after the
service, QEMU manager and UI exist would be expensive. At the same time a
Windows emulator handles sensitive material by nature: keyboard input, clipboard
bridges, shared folders, account tokens in Android apps and full host paths.

Logs are also the easiest place to accidentally create a data leak, a path
traversal or a crash. A logger that throws on disk-full, or writes a password
because a caller labelled a field `token`, is worse than no logger.

## Decision

### Record format

- One JSON object per line (`veldroid.log.v1`), no trailing whitespace, stable
  keys, UTF-8.
- Every written record has `timestamp_ms`, `level`, `component`, `instance_id`,
  `message` and `suppressed_fields`.
- `debug`, `info`, `warning`, `error`. The logger filters below a configurable
  minimum before it writes.
- The clock is injected, so tests do not sleep and timestamps are deterministic.
- Messages are capped at 4096 bytes, components at 64, fields at 16 × 256,
  instance ids at 48. Truncation happens on a code-point boundary, never inside
  a UTF-8 sequence.
- Control characters become spaces or `?`. A JSON line can never contain a
  physical newline.

### Redaction

- A key-name denylist (password, secret, token, credential, clipboard, keycode,
  keystroke, private, session key, ...) suppresses the whole field and increments
  `suppressed_fields`. The logger does not attempt to redact values by pattern;
  caller field names are the contract.
- An instance id that is not a safe file-name component is dropped rather than
  logged.
- The logger never records guest content, clipboard contents, keystrokes, file
  contents or arbitrary request/response bodies. There is no API for "log this
  blob".
- `sanitise` always produces a safe record, even if `validate` was not called.
  `validate` is for callers and tests that want to see the warnings.
- A serialisation failure falls back to a fixed minimal record. Logging never
  throws into application code, and a sink failure is reported by return value.

### Rotation

- `RotatingFileSink` appends and rotates before a line would exceed
  `max_bytes` (default 4 MiB).
- `app.log.1` is the newest rotated file; `max_files` (default 3) bounds the set.
  `max_files = 0` discards old data.
- A single record larger than `max_bytes` is still written to an empty file. The
  cap is a rotation threshold, not a hard disk quota; the record caps above keep
  the overshoot bounded.
- The sink is not thread-safe. `Logger` serialises writes with a mutex, and the
  sink must outlive the logger.
- A failed rotation reopens the existing file so records are not lost.
- `remove_log_files` is the file-level deletion tool. It removes the active file
  and retained siblings, ignores missing files and reports the first file that
  cannot be removed (for example because a sink is still open).

### Diagnostics report

- `collect_diagnostics` probes the host once and records the probe backend,
  product/version, optional safe instance id and the full `HardwareInfo`.
- Values that were not measured are printed as `Not measured`, not as zero or
  `false`. The JSON report also lists them in `unmeasured_fields`, so a machine
  reader cannot mistake a default for data.
- Renderer-related facts (for example software rendering) are supplied by the
  caller. The report never upgrades a software renderer to "GPU accelerated".
- Booleans that come from a probe are reported as available/unavailable,
  detected/not detected or confirmed/not confirmed. The report does not claim a
  capability that was not probed, and it does not turn `false` into a measured
  zero.

### Support bundles

- `plan_support_bundle` validates the destination, file names (flat, safe,
  non-reserved), file count and total byte cap, then produces a plan. It reads
  metadata only.
- `describe_support_bundle` lists every source path, every bundle file name and
  every category that is never collected. The UI must show this before export.
- `export_support_bundle` refuses unless the caller passes
  `paths_acknowledged = true`; that flag exists only for the consent step. It
  also refuses a non-empty destination, re-validates the plan (sources can change
  between preview and export), writes `diagnostics.txt` and `diagnostics.json`,
  copies the planned files and cleans up a partial write on failure.
- Guest storage, shared folders, clipboard, keystrokes, credentials, network
  captures and any file not listed in the plan are never included.

## Why not the alternatives

| Option | Why it was rejected |
| --- | --- |
| Plain text log lines | Not machine-readable, ambiguous fields, harder to redact and test |
| Windows Event Log | Requires installation/elevation, harder to bundle and test cross-platform, not portable to development builds |
| A third-party logging framework | Adds a dependency for a small, well-defined format; redaction and rotation still need product-specific rules |
| Log everything and redact at export | Sensitive data would already be on disk; a bundle is not the only way logs get copied |
| Zip the bundle in-product | Compression is not required for a handful of text files and adds a format/dependency surface; the destination directory is enough today |
| Delete a lock file to stop logging | A crashed process leaks the lock; the OS releases an open handle automatically (same reasoning as ADR 0009) |

## Consequences

- A careless caller can still put a secret in a *message* rather than a field.
  The denylist protects structured fields, not prose. Review and tests are the
  remaining control.
- Logs are not an audit trail and must not be treated as tamper-proof.
- Rotation can briefly exceed the cap when one record is larger than the file
  limit; the record caps bound that case.
- Support bundles are directories, not archives; the UI can offer a "show
  folder" action and the user can compress it with the OS.
- The exact log and bundle locations depend on the user-data root chosen with the
  installer work (M7). The API takes explicit paths today.
- The UI deletion control is still Milestone 5 work; the file-level tool is
  available now and is what the UI will call.

## Open items

- Wire the logger into the QEMU process manager and guest session when those
  components exist.
- Add a log viewer and a deletion button to the desktop shell (M5).
- Decide retention beyond the per-file rotation policy (age-based pruning).
- Redact known-sensitive *message* prefixes once real failure paths exist.
