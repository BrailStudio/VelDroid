# ADR 0005 — Keymaps live on the host in normalized coordinates

**Status:** Accepted · **Date:** 2026-12-03

## Context

Users invest significant time in control layouts. Android updates, instance
clones and resolution changes must not destroy them.

## Decision

- Store keymaps as JSON files on the host, under the user's profile, never
  inside the guest image.
- Store control positions and sizes normalized to `[0, 1]` relative to the guest
  screen.
- Convert to pixels only at the last moment, for the overlay and for touch
  injection.
- Keep the profile keyed by Android package id plus a profile name so one game
  can have several layouts.
- Detect duplicate key bindings and report them; do not auto-resolve.

## Consequences

- A 4:3 resolution change or a different window size does not break a layout.
- Profiles are exportable and reviewable in a text diff.
- Macros remain user-authored; nothing here bypasses anti-cheat.

## Alternatives considered

- Absolute pixel coordinates: breaks on every resolution change.
- Guest-side storage: wiped by Android updates and harder to back up.
- Database-only storage: poor for sharing single profiles.
