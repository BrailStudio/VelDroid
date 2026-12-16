# VelDroid architecture

This document describes the intended structure. It is a working baseline, not a
claim that every component exists.

## Layers

```
┌──────────────────────────────────────────────────────────────┐
│ apps/desktop            Qt 6 Quick UI (unprivileged)          │
│  Home · My Games · Keymapping · Performance · Settings        │
└───────────────────────────┬──────────────────────────────────┘
                            │ authenticated local IPC (planned)
┌───────────────────────────▼──────────────────────────────────┐
│ core service            instance lifecycle, hardware probe,   │
│  configuration · process manager · update manager             │
└───────┬───────────────────────┬───────────────────────┬──────┘
        │                       │                       │
┌───────▼────────┐      ┌───────▼────────┐      ┌───────▼──────┐
│ virtualization │      │ graphics       │      │ gaming       │
│ QEMU + WHPX    │      │ renderer mgr   │      │ input/keymap │
└───────┬────────┘      └───────┬────────┘      └───────┬──────┘
        │                       │                       │
        └──────────────┬────────┴───────────────┬───────┘
                       ▼                        ▼
              AOSP-derived x86_64 guest   Windows APIs (Raw Input,
              + VelDroid guest services   named pipes, ETW, DXGI)
```

## Boundaries that must not be crossed

1. **The UI is unprivileged.** It talks to the service through a versioned,
   authenticated local channel. The UI never builds QEMU command lines.
2. **Configuration is data, not code.** Every persisted document carries a
   schema version and is validated before use. Unknown fields are ignored;
   newer schemas are refused rather than misinterpreted.
3. **Keymaps live outside the guest.** Android updates must never erase user
   control profiles.
4. **Virtualization is not graphics.** WHPX accelerates CPU execution only.
   The active renderer is detected and reported separately.
5. **No silent system changes.** VelDroid never disables Hyper-V, VBS,
   Credential Guard or Memory Integrity, and never enables Windows features
   without the user's explicit action.
6. **Guest control is not a command interface.** Host↔guest messages are a fixed,
   versioned schema over virtio-serial. There is no shell, file path or arbitrary
   RPC in the channel (ADR 0008).

## Current components

| Library | Responsibility | Tested |
| --- | --- | --- |
| `veldroid_core` | Hardware model, configuration schema/store, profile advisor, logging/diagnostics | yes |
| `veldroid_virtualization` | QEMU argv planning, accelerator selection, process containment | yes |
| `veldroid_graphics` | Renderer catalog, selection, honest labels | yes |
| `veldroid_gaming` | Keymap schema, validation, conflicts, input state, game library records (built from `veldroid_packages` inspection) | yes |
| `veldroid_protocol` | Guest control-channel framing, envelopes, payload validation | yes |
| `veldroid_packages` | ZIP reading and decompression, APK ABI inspection, binary manifest and `resources.arsc` string parsing | yes |
| `apps/desktop` | Qt Quick shell; My Games and Settings read and write the real stores | manual |

### Interim store ownership

The desktop shell currently links the stores directly and is their only writer.
This is a deliberate, temporary exception to boundary 1: the desktop process
hosts what the service will own, so there is still exactly one writer and the
stores keep their OS locks. `LibraryController`, `InstanceController` and
`KeymapController` are the only callers. When the service process and its IPC
channel exist, they become clients of it and store ownership moves behind the
boundary; the UI code does not change shape, only its transport does.

## Launch sequence (target)

1. Probe host and capabilities.
2. Load instance configuration and validate it against detected limits.
3. Acquire per-instance locks and check the disk image.
4. Build a QEMU argv vector (never a shell string).
5. Start the service-side process with a job object so QEMU dies with VelDroid.
6. Attach the control channel and discover guest boot state from framed
   `hello`/`boot_state` messages, not screen scraping.
7. Expose measured metrics; label everything unmeasured as unknown.
8. On shutdown, ask Android to power off, then terminate QEMU after a timeout.
9. Persist a diagnostic record on any failure.

## Renderer honesty rule

`RendererInfo::hardware_accelerated` and `validated_on_windows` are separate
flags. A renderer may be hardware-accelerated but unvalidated. The performance
dashboard must show both. `veldroid_graphics` defaults to software and refuses
to label it as hardware acceleration in any code path.

## Configuration storage (planned)

```
%LOCALAPPDATA%\VelDroid\
    settings.json
    Keymaps\<game_id>\<profile>.json
    GameProfiles\<package_id>.json
    Instances\<instance_id>\instance.json
    Instances\<instance_id>\system.qcow2
    Logs\
```

`InstanceConfig`, `KeymapProfile` and `GameLibraryEntry` already round-trip
through JSON with schema versioning. `InstanceConfigStore`, `GameLibraryStore`
and `KeymapStore` (ADR 0009) write through the shared
`core::write_file_atomically()` helper: a flushed temporary file and an atomic
replace, while holding an exclusive OS writer lock. Migration history is still
pending.

## Open architectural questions

Tracked in `docs/ROADMAP.md` and the PRD section 17: guest API level, QEMU build
provenance, graphics bridge, guest drivers, legal ARM translation, Google
services strategy, USB passthrough scope and minimum hardware.
