# Logging and diagnostics

Status: library foundation, unit tested. Not yet wired into a service or the UI.
See ADR 0010 for the rationale.

## Log record format

One JSON object per line. Written by `veldroid::core::Logger`, schema
`veldroid.log.v1`.

```json
{"component":"core","fields":{"cores":"4"},"instance_id":"gaming","level":"info","message":"instance started","schema":"veldroid.log.v1","suppressed_fields":0,"timestamp_ms":1700000000000}
```

| Field | Meaning |
| --- | --- |
| `schema` | Always `veldroid.log.v1` |
| `timestamp_ms` | Unix epoch milliseconds, set by the logger's clock |
| `level` | `debug`, `info`, `warning` or `error` |
| `component` | Short subsystem name, at most 64 bytes |
| `message` | Human-readable text, at most 4096 bytes |
| `instance_id` | Safe instance id, or `""`; never a path |
| `fields` | Optional flat string map, at most 16 entries |
| `suppressed_fields` | Fields dropped by the redaction/limit policy |

`Logger` applies a minimum level, stamps the record, calls `sanitise`, then asks
the sink to write one line. A sink failure is returned as `false`; it is not an
exception. The logger is thread-safe; a `RotatingFileSink` is not, so use the
sink through a logger.

`validate(record)` reports contract problems without being required: `sanitise`
always produces a safe record. A zero timestamp means "the logger will stamp
this", so it is not an error.

## Redaction rules

These key names (case-insensitive, substring match) are dropped entirely:

```
password passwd secret token api_key apikey private credential
clipboard keystroke key_event keycode key_code session_key
```

Dropped fields increment `suppressed_fields`; the rest of the record is still
written. An instance id that is not `[a-z0-9-]`, 1–48 characters, not starting
with a dash, is cleared.

Do not log:

- clipboard contents, keystrokes or key codes;
- guest application data, shared-folder contents or file contents;
- credentials or tokens, even in a field with an innocent name;
- arbitrary request/response bodies.

The denylist protects structured fields, not prose. A secret placed in `message`
is the caller's mistake. There is deliberately no API that accepts a blob to
dump.

## Rotation

```cpp
veldroid::core::LogRotationPolicy policy;
policy.max_bytes = 4U * 1024U * 1024U; // default
policy.max_files = 3;                 // app.log.1 .. app.log.3

std::string error;
auto sink = veldroid::core::RotatingFileSink::open(path, policy, error);
```

- The active file is appended to. Before a line that would push it past
  `max_bytes`, the active file becomes `.1`, old `.1` becomes `.2`, and so on.
- `max_files = 0` deletes the active file on rotation instead of retaining it.
- A single line larger than `max_bytes` is written to an empty file. The cap is a
  rotation threshold, not a hard quota; record caps bound the overshoot.
- If rotation fails, the sink reopens the existing file and keeps logging rather
  than losing records.
- Deletion: `remove_log_files(path, policy, error)` removes the active file and
  retained siblings, ignores missing files and stops at the first file it cannot
  remove (for example an open sink). The UI control is M5 work; this is the
  file-level tool it will call.

## Diagnostics report

```cpp
auto probe = veldroid::core::make_platform_hardware_probe();
const auto report = veldroid::core::collect_diagnostics(*probe, instance_id);
const auto text = veldroid::core::diagnostics_to_text(report);
const auto json = veldroid::core::diagnostics_to_json(report);
```

The report includes product/version, probe backend, CPU, memory, GPU, OS,
storage, virtualization and any caller-supplied facts (for example the active
renderer). It reads no guest or user files.

Honesty rules:

- Unmeasured values print as `Not measured`. They are also listed in the JSON
  `unmeasured_fields` array.
- Probe booleans are `confirmed` / `not confirmed`. The report does not infer a
  capability from a GPU name.
- A software renderer fact stays "software". Nothing in this module can label it
  as GPU acceleration.
- The report is not a benchmark and contains no frame-time or FPS claims.

## Support bundles

```cpp
std::string error;
auto plan = veldroid::core::plan_support_bundle(
    report,
    destination_directory,
    {{log_path, "app.log"}},
    veldroid::core::SupportBundlePolicy{},
    error);

// Show this to the user. It lists every source path and what is excluded.
const auto preview = veldroid::core::describe_support_bundle(plan);

// Only after the user agrees:
veldroid::core::export_support_bundle(plan, /*paths_acknowledged=*/true, error);
```

- The destination must be an empty or non-existent directory. Export never
  overwrites a file and refuses a destination that is not a directory.
- The plan rejects unsafe or reserved file names, duplicate names, missing
  sources, more than `max_files` files and more than `max_total_bytes`.
- Export re-validates the plan because files can change between preview and
  write. A partial write is removed on failure.
- The bundle contains `diagnostics.txt`, `diagnostics.json` and exactly the
  planned files. It is a directory, not a zip.
- Guest storage, shared folders, clipboard, keystrokes, credentials, network
  captures and unlisted files are never included.

## Privacy and limitations

- The log directory is chosen by the caller. The user-data root is undecided
  until the installer work (M7).
- Logs are not tamper-proof and are not an audit trail.
- Rotation limits disk use but does not implement age-based retention.
- The logger, diagnostics report and bundle API are libraries. Nothing writes a
  log file in production yet, and the desktop UI has no log viewer or deletion
  button.
