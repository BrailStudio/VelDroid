# ADR 0004 — Renderer capability must be reported, not assumed

**Status:** Accepted · **Date:** 2026-12-03

## Context

WHPX accelerates CPU execution only. Android games need OpenGL ES/Vulkan, which
requires a graphics bridge that has not been proven on Windows yet. Marketing
pressure encourages calling any virtual GPU "hardware accelerated".

## Decision

Split the notion of a renderer into explicit facts:

- `hardware_accelerated` — the renderer uses the host GPU.
- `validated_on_windows` — a documented test matrix pass exists.

`RendererManager` defaults every non-software renderer to unavailable. Software
is always available and is labelled "no GPU acceleration" in every code path.
Selecting an unavailable renderer falls back and returns a human-readable note
instead of failing silently.

The performance dashboard displays host CPU and guest FPS separately, and any
value that was not measured is shown as "Not measured".

## Consequences

- Early builds will honestly show a software renderer.
- Enabling a bridge is a one-line availability change once evidence exists.
- No code path can present software rendering as GPU acceleration without
  changing this ADR.

## Alternatives considered

- Feature flags in the UI only: too easy to bypass.
- Assuming VirtIO GPU equals acceleration: factually wrong for OpenGL ES.
