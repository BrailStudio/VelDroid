# Roadmap

Mapped to PRD section 14. Each milestone has an exit criterion that must be met
before the next one starts. Dates are intentionally absent until Milestone 1
produces real measurements.

## M0 — Scaffold (done in this repository)

- Monorepo layout, CMake, CI, docs, ADRs.
- Core domain logic with unit tests: configuration schema, hardware model,
  profile advisor, QEMU argv planner, renderer catalog, keymap schema, input
  state, game profiles.
- Qt Quick shell with the five primary pages and the first-run wizard skeleton.

**Exit:** CI builds and tests pass on Windows. UI shells launch manually with Qt.

## M1 — Technical proof of concept

- Obtain or build a legally distributable AOSP-derived x86_64 image.
- Pin a QEMU build and document its provenance and license.
- Boot Android under QEMU with WHPX. Fall back to TCG for comparison.
- Display Android in a window, prove keyboard/mouse input reaches the guest.
- Verify user-mode networking and install one test APK.
- Record CPU, RAM, renderer and frame-time data on a documented reference PC.

**Exit:** repeatable boot on supported hardware with documented virtualization
and graphics behaviour. No UI work happens before this.

## M2 — Core emulator engine

- QEMU process manager with job-object containment.
- Instance configuration persistence, atomic writes, migrations.
- Virtual disk creation and growth policy.
- Start/stop/restart and graceful Android shutdown.
- Guest status detection and structured logging.

**Exit:** an instance can be managed without typing QEMU commands.

## M3 — Graphics and performance

- Prove or reject gfxstream, VirGL and ANGLE on Intel, AMD and NVIDIA.
- Renderer detection and fallback with honest labels.
- Resolution, DPI, FPS configuration and Low/Medium/High presets.
- Measured dashboard: host CPU/RAM, guest FPS, frame-time distribution.

**Exit:** measured rendering on the reference matrix, with software fallback.

## M4 — Gaming input

- Raw Input capture, focus-loss safety, release hotkey.
- Tap, D-pad, joystick, swipe, shooting mode, sensitivity.
- Visual editor with drag, resize, conflict detection.
- Per-game profiles, import/export, regression tests.

**Exit:** core control types usable in at least three tested titles.

## M5 — Desktop product

- Dashboard, library, settings, performance page, help and diagnostics.
- First-run wizard with real checks and real downloads.
- APK installation flow with architecture errors explained.

**Exit:** a non-developer can install, configure and operate VelDroid.

## M6 — Integration and compatibility

- Shared folders, clipboard, audio, network diagnostics.
- USB passthrough investigation and scoped support.
- ARM translation evaluation (legal, redistributable only).
- Public compatibility reports and recovery flow.

**Exit:** compatibility matrix passes or limitations are documented.

## M7 — Release candidate

- Installer, uninstaller, code signing, update channels, rollback.
- Privacy and license review, security review, hardware regression pass.

**Exit:** PRD section 15 checklist passes with no critical security or
data-loss defects.

## Immediate next actions

1. ~~Decide the guest API level~~ — ADR 0006 selects Android 15 / API 35,
   provisionally until issue #3 proves a virtio-capable image boots.
2. Produce a reproducible QEMU Windows build recipe (issue #2; draft plan in
   `docs/QEMU-BUILD.md`, not yet executed).
3. ~~Write the benchmark harness before the first boot~~ — schema v1 is in
   `tools/benchmark/` with CI tests; it still needs the real frame-time capture
   path.
4. ~~Add the IPC schema draft before the service exists~~ — v1 guest control
   protocol is specified in `docs/guest-protocol.md` and implemented in
   `protocol/`, including a host boot-session state machine with injected time;
   the guest agent itself is still Milestone 1/2 work.
5. Wire the QEMU chardev to `GuestChannel` inside the service once issue #2
   produces a runnable binary. The binder already joins `FrameDecoder` and
   `GuestSession`, adds a distinct `connection_failed` state and recovery advice
   for hangs/faults, and is tested with synthetic bytes; the real chardev and
   guest agent are still missing.
6. ~~Persist instance configuration atomically~~ — `InstanceConfigStore` (ADR
   0009) writes a flushed temporary file, renames it atomically, holds an OS
   writer lock for its lifetime and reports a newer schema as a distinct state.
   Tested through the real filesystem, including a second writer.
7. ~~Add structured logging and diagnostics before the service exists~~ — JSON
   log records with field redaction, size-capped rotation and a file-level
   deletion tool (ADR 0010); diagnostics reports mark unmeasured values instead
   of guessing, and support bundles require an explicit, path-listing consent
   step. Tested, but not yet wired into a service or UI.
8. ~~Contain the QEMU process~~ — `ProcessManager` launches an argv vector
   without a shell, assigns the child to a kill-on-close Windows job object
   before it runs, holds a per-instance OS lock, and drives
   running/stopping/killing/stopped/failed states with injected time. Unit
   tested with fakes and integration tested against real child processes on
   Windows; not yet run against QEMU.
9. ~~Turn keymap controls into deterministic touches~~ — `TouchMapper` maps
   normalized tap, D-pad, joystick, repeated-tap, swipe and shooting-mode
   controls to bounded, timestamped `TouchEvent` samples with injected time
   (docs/input-mapping.md). Unit tested only; there is still no guest transport,
   so in-game behaviour and latency remain unmeasured.
10. ~~Add focus-safe input capture policy~~ — `InputCaptureManager` refuses
    capture while unfocused, never restores it automatically, releases every held
    key on focus loss/shortcut/host release and detects an exact-modifier
    `Ctrl+Alt+Esc` shortcut. `Win32RawInput` registers raw keyboard/mouse without
    input sinks, hooks or legacy suppression, and restores cursor clipping on
    release (docs/input-capture.md). Compiles on Windows; OS-level delivery still
    needs the manual test in issue #14.
11. ~~Show a frame-rate overlay~~ — `FpsMeter` computes a rolling one-second rate
    from presented-frame timestamps with injected time, and the QML shell draws a
    bottom-right `FPS 60` / `FPS --` pill (docs/fps-counter.md). No renderer calls
    `recordFrame()` yet, so the overlay honestly stays unmeasured.
12. ~~Bind the keymap editor to `KeymapProfile`~~ — `KeymapEditor` is a
    platform-independent draft: add/move/resize/delete with clamped normalized
    coordinates, canonical key assignment, per-type options, schema-1
    import/export, defaults, dirty tracking and a bounded undo/redo history
    (docs/keymap-editor.md). Validation and `find_key_conflicts` output are
    returned on every change. Unit tested; the Qt page still renders hardcoded
    controls and there is no test-mode preview or keymap file store.
13. ~~Explain unsupported APK architectures instead of failing generically~~ —
    `read_zip_directory` reads only the ZIP central directory, and
    `inspect_apk_file` / `inspect_apk_entries` / `inspect_apk_bundle` classify
    native ABIs for single APKs and split sets. ARM-only packages get an
    explicit "no ARM translation" explanation, 32-bit x86 is not treated as
    native, and `.apks`/`.xapk` files point at the split flow
    (docs/apk-install.md). Unit tested; there is still no adb transport,
    progress, cancellation or UI.
14. ~~Read package metadata from Android binary XML~~ —
    `parse_android_manifest` parses UTF-8 and UTF-16 string pools, bounds checks
    every chunk and index, resolves `android:` attributes by name or resource ID,
    and returns the package name, version code/name, `<uses-sdk>` levels or
    codenames and split name (docs/apk-install.md). Unit tested with synthetic
    documents.
15. ~~Decompress APK entries so the manifest can be read~~ — `read_zip_entry`
    reads stored and deflated entries through zlib 1.3.1 with a caller-supplied
    output cap, and `inspect_apk_file` attaches `ManifestInfo` when
    `AndroidManifest.xml` parses. A manifest that cannot be read degrades to an
    ABI-only result plus a warning. Unit tested with synthetic archives;
    signature verification, split-part manifests and the install transport are
    still missing.
16. ~~Persist "My Games" records atomically~~ — `GameLibraryEntry` (schema 1)
    stores inspection metadata and an `Unverified` compatibility default in one
    JSON file per package. `GameLibraryStore` lists, loads, saves and removes
    records under an exclusive writer lock through the new shared
    `core::write_file_atomically()` helper, which `InstanceConfigStore` now uses
    too. Corrupt records are reported and skipped, never guessed at
    (docs/game-library.md). Unit tested; no UI, no install transport and no
    signature trust.
17. ~~Build library records from APK inspection~~ —
    `library_entry_from_inspection` maps `ApkInspection` and `ManifestInfo` into
    a `GameLibraryEntry`, prefers x86_64, refuses split parts/bundles and missing
    manifests, and keeps compatibility `Unverified`. The application label
    becomes `display_name`; inspection resolves a `@string/...` label from
    `resources.arsc` when possible, and it otherwise stays empty.
    `add_apk_to_library` runs the
    whole host-side add (size, inspection, conversion, atomic save) and returns
    inspection warnings even on failure. Tested end to end with synthetic APKs.
    The desktop "Add APK" flow and install transport are still missing.
18. ~~Persist keymap profiles~~ — `KeymapStore` owns
    `Keymaps\<game_id>\<profile>.json` under an exclusive lock, uses the shared
    atomic writer, refuses unsafe game ids and profile names (including Windows
    device names), reports `NotFound`/`Loaded`/`Invalid`/`NewerSchema`, and
    deletes the per-game directory when the last profile goes away. No UI is
    bound to it yet and no migration history exists.
19. ~~Read string resources from `resources.arsc`~~ —
    `resolve_string_resource()` resolves one `TYPE_STRING` entry from a compiled
    resource table, bounds checks every chunk, supports sparse and 16-bit entry
    offsets and prefers the default configuration over the first alternative
    one. Complex entries, non-string values, missing entries and malformed tables
    stay unresolved. Unit tested with a synthetic table builder.
    `inspect_apk_file()` now uses the reader for recorded label and
    `versionName` references (64 MiB cap); unresolved references stay empty and
    add a warning. Split part manifests are still not read.
20. ~~Bind My Games to the library store~~ — `LibraryController` owns one
    `GameLibraryStore` under the app data directory, lists records, adds a local
    APK through `add_apk_to_library()` and removes records. Inspection warnings,
    skipped/corrupt records and a locked or unusable directory are surfaced on
    the page instead of hidden; adding stays disabled when the store cannot
    open. The page has a real Add APK file picker, per-record compatibility
    badges and a Remove that deletes the record only. Inspection still runs
    synchronously on the UI thread, there is no install transport, and nothing
    has been exercised against a real APK or a booted guest yet.
21. ~~Persist the instance from Settings~~ — `InstanceController` owns the
    `InstanceConfigStore`, seeds a first instance from `recommend()` when no file
    exists, loads an existing one and writes atomically on Save. Settings edits
    vCPUs, RAM, FPS and audio; a manual performance edit moves the preset to
    Custom, "Recommended" restores the advisor's allocation, validation warnings
    are listed, and saving is disabled when the file is invalid, written by a
    newer build or the store cannot open. `safe_ram_limit_mb()` and
    `safe_vcpu_limit()` were added to the advisor so the controls cannot offer an
    allocation `validate_allocation()` would reject. No launch reads the saved
    configuration yet, and the UI path has not been exercised by hand.
22. ~~Make the Performance presets apply a real allocation~~ —
    `allocation_for_preset()` moves the per-preset budgets out of `recommend()`
    so the advisor and the Performance page cannot drift; `recommend()` calls it.
    Clicking Low/Medium/High applies that allocation to the instance, replaces a
    Custom profile and marks it dirty, leaving the write to Save. `Custom` has no
    fixed allocation and is refused as a preset. Unit tested in the advisor; the
    page itself is only compile-checked.
23. ~~Wire the Keymapping page to the editor and store~~ — `KeymapController`
    loads `<AppData>\VelDroid\<app>\Keymaps\com.veldroid.practice\default.json`
    into a `KeymapEditor`, falling back to `default_fps_layout()` when the file
    does not exist. Dragging moves a control, the size slider resizes it, the
    chips add controls, and a binding is captured from the next key press through
    the documented key names. Undo/redo/reset/save all go through the editor and
    the store writes atomically; a profile that is invalid or from a newer build
    disables editing and is left untouched. Conflicts and validation findings are
    listed with their severity, and Save is disabled while an error remains. The
    page edits a practice profile because no launch flow names the running game
    yet; nothing here has been run by hand.
24. ~~Take the placeholders off the Home page~~ — the instance card shows the
    saved allocation, preset, unsaved state and, for a fresh install, the path
    that Save will create; the "Recent games" placeholder became a Library card
    that lists the first four records with their compatibility and states the
    empty/locked cases. Both read the same controllers as their own pages, so the
    home screen cannot disagree with them. Booting is still absent, and the badge
    still says so.
25. ~~Make the setup wizard report and save real state~~ — the Storage step shows
    the actual configuration and library paths instead of a guessed
    `%LOCALAPPDATA%` location, and the Ready step states whether the instance is
    saved, offers Save, and reports the controller's status. The first-run
    download and location picker are still Milestone 2/M5; nothing else is
    written and the guest still does not boot.
26. ~~Make CI exercise the QML instead of only compiling it~~ — the desktop
    workflow now starts `veldroid_desktop.exe` against the `offscreen` plugin
    for twelve seconds and fails when it exits early or when Qt logs a QML
    error, so a broken page fails the run instead of shipping green. It proves
    the QML parses, resolves its types and binds at startup; it does not click
    anything. Green since `5da5cde` (Desktop shell run #14). The failing first
    runs caught two real runtime faults: missing `REQUIRES 6.5` left QTP0001 old
    so the module was not under `:/qt/qml/`, and nested QML files were not at the
    module root, so `loadFromModule` could not find `Main`.
