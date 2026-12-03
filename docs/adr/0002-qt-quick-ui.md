# ADR 0002 — Qt 6 Quick for the desktop shell

**Status:** Accepted · **Date:** 2026-12-03

## Context

The UI must be a native Windows desktop application with a modern dark identity,
low idle overhead, a live emulator view and a drag-and-drop keymap editor.

## Decision

Use C++20 with Qt 6 (Quick, Quick Controls 2, Layouts). The UI is a thin client:
all domain rules live in `core`, `virtualization`, `graphics` and `gaming`, and
the UI consumes validated data.

- The desktop build is optional (`VELDROID_BUILD_DESKTOP=OFF` by default) so CI
  and headless development do not require Qt.
- A single `Theme` singleton owns colours, spacing and typography.
- QML never constructs QEMU command lines or reads guest files directly.

## Consequences

- Qt LGPL/GPL/commercial obligations must be satisfied before distribution.
- Qt Quick gives hardware-accelerated composition and a good path to embedding a
  guest display surface later.
- Contributors need a Qt 6.5+ installation for UI work.

## Alternatives considered

- WinUI 3: excellent Windows integration, weaker tooling for a custom-drawn
  game overlay and Linux-based contributors.
- Electron: unacceptable memory overhead for a performance-focused emulator.
- Dear ImGui: fast to prototype, poor for a consumer app shell.
