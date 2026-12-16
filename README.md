# VelDroid

[![CI](https://github.com/BrailStudio/VelDroid/actions/workflows/ci.yml/badge.svg)](https://github.com/BrailStudio/VelDroid/actions/workflows/ci.yml)

<p align="center">
  <img src="docs/assets/branding/veldroid-logo.svg" alt="VelDroid" width="640">
</p>

**Android gaming, configured around your PC.**

VelDroid is a Windows desktop Android emulator built on QEMU with a legally
distributable AOSP-derived x86_64 guest. It targets modest Windows 10/11
machines first, with Low/Medium/High performance profiles, honest hardware
reporting and a full keyboard/mouse mapping subsystem.

> **Status: pre-alpha / milestone 0.**
> This repository currently contains the product scaffolding, the core domain
> logic that can be tested without a hypervisor, and CI. It does **not** boot
> Android yet. Milestone 1 (technical proof of concept) is where QEMU, WHPX and
> a real guest image get proven. We will not claim a capability before it is
> measured.

## Why this repo exists

The PRD (`docs/PRD.md`) sets the product direction. The engineering
priority is not the dashboard — it is a repeatable, measurable Android boot. This
repository is structured so that the desktop UI, virtualization layer, graphics
stack, input system and Android guest can evolve independently.

## What is here today

| Area | State |
| --- | --- |
| Repository layout, build system, CI | Done |
| `core`: config model + validation, atomic config store, hardware probe, profile advisor, structured logging + diagnostics | Implemented, unit tested |
| `virtualization`: QEMU command planning + accelerator selection + job-object process containment | Implemented, unit tested |
| `graphics`: renderer catalog/selection with honest labels, presented-frame FPS meter | Implemented, unit tested |
| `gaming`: keymap model, import/export, validation, input state tracker, focus-safe capture policy | Implemented, unit tested |
| `protocol`: guest control-channel framing, message validation and boot-session state machine | Implemented, unit tested |
| `apps/desktop`: Qt 6 Quick shell, dark theme, five pages; My Games reads the real library, Settings persists the instance, Keymapping edits and saves a profile | Scaffolded |
| `tools/benchmark`: validated, comparable benchmark records | Implemented, unit tested |
| Android guest image | Documented plan, not built |
| QEMU boot, WHPX, renderer bridge | Milestone 1 work |

Nothing in this table is a compatibility guarantee.

## Repository layout

```
apps/desktop        Qt 6 Quick desktop application (optional build)
core                Hardware detection, configuration persistence, performance advisor, logging/diagnostics
virtualization      QEMU command planning, WHPX/TCG accelerator selection, process containment
graphics            Renderer catalog and selection (honest capability labels)
gaming              Keymapping model, input state machine, game profiles
protocol            Host-guest control channel framing and message schemas
packages            ZIP/APK inspection and Android binary manifest parsing
integration         File sharing, clipboard, audio, networking, USB (planned)
android             Guest image build and guest service notes (planned)
installer           WiX packaging (planned)
tests               GoogleTest unit tests
tools               Benchmark harness and developer utilities
docs                Architecture, ADRs, roadmap, formats
```

## Build

Developer builds require CMake 3.24+, a C++20 compiler and network access to
download dependencies. See `docs/BUILDING.md`.

```powershell
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

Building the desktop shell additionally requires Qt 6.5+:

```powershell
cmake --preset desktop
cmake --build --preset desktop
```

## Documentation

- `docs/ARCHITECTURE.md` — layers, boundaries, data flow
- `docs/ROADMAP.md` — milestones M1–M7 mapped to the PRD
- `docs/BUILDING.md` — prerequisites and presets
- `docs/QEMU-BUILD.md` — draft pinned QEMU/WHPX build plan (M1)
- `docs/GUEST-IMAGE.md` — guest image routes, boot evidence and provenance rules (M1)
- `docs/BENCHMARKING.md` — benchmark schema, commands and limits
- `docs/guest-protocol.md` — host/guest control protocol v1
- `docs/logging-and-diagnostics.md` — log format, redaction, rotation and support bundles
- `docs/process-management.md` — QEMU launch, job-object containment and the process state machine
- `docs/PRD.md` — product requirements document
- `docs/keymapping-format.md` — keymap profile schema v1
- `docs/game-library.md` — My Games records, compatibility defaults and storage rules
- `docs/input-mapping.md` — touch mapping conventions and untested guest transport
- `docs/input-capture.md` — Raw Input, focus safety, release shortcut and stuck-key rules
- `docs/fps-counter.md` — bottom-right frame-rate overlay and its measurement rules
- `docs/assets/branding/` — logo files, palette and brand usage rules
- `docs/adr/` — architecture decision records
- `docs/LICENSING.md` — component licensing status (incomplete on purpose)
- `SECURITY.md` — vulnerability reporting and security posture

## Non-goals

VelDroid does not bypass anti-cheat, device integrity or application security
controls. It does not bundle Google Play Services without licensing, and it does
not promise that every Android game will run or run well. Hardware requirements
in the PRD are engineering targets, not guarantees.

## License

The project is currently **all rights reserved** while component licensing is
reviewed. See `docs/LICENSING.md` before redistributing anything from this
repository.
