# ADR 0007 — Benchmark records are validated, comparable data

**Status:** Accepted · **Date:** 2026-12-03

## Context

Every performance claim in the PRD is conditional on the host, the guest image,
the QEMU build, the accelerator, the renderer, the resolution and the FPS cap.
Results collected without that context are not comparable, and results collected
after the fact tend to be missing exactly the fields that would explain a
regression.

The benchmark harness must exist before the first Android boot, so the first boot
produces evidence instead of a screenshot.

## Decision

1. A benchmark run is a **JSON document with a versioned schema** (`schema_version`
   currently `1`). Anything that cannot be validated is refused, not stored.
2. The harness records context as **required fields**: CPU model and core counts,
   RAM, Windows build, GPU name/vendor/driver, VelDroid commit, QEMU version,
   accelerator, renderer and its acceleration/validation flags, guest image
   version and API level, resolution and FPS cap.
3. Missing context is an **error**. Unknown values are never silently defaulted.
4. Frame statistics are computed from **per-frame timings**, not from a reported
   average. The 1% low is the FPS equivalent of the mean of the slowest 1% of
   frames, so spikes stay visible.
5. Comparing two records from **different contexts is refused** unless the
   caller passes `--allow-different-context`, and the output always lists the
   differing fields.
6. Software rendering and TCG are recorded **as they are** and produce warnings.
   The harness never upgrades a label to "GPU accelerated".
7. A deterministic **self-test** proves the schema, statistics and comparison
   guard without needing a hypervisor, a GPU or a booted guest.

## Consequences

- The first measured boot is directly comparable with later runs, including after
  driver or image updates, because the difference is explicit.
- The harness cannot measure guest FPS or frame times by itself yet. In M1 it
  validates and stores timings supplied by the capture tool; wiring it to the
  graphics bridge is M3 work. Until then, `measurement.status` is `self_test` or
  must name the capture source in the run's `extra` block.
- The Windows host probe uses documented Win32 APIs and marks fields it could
  not read. It does not shell out to `wmic` or parse localized text.
- Benchmark records can be attached to issues and compared in CI without a
  database.

## Alternatives considered

- **CSV/Excel results**: easy to edit silently, no schema, no context guard.
- **Free-form JSON**: same problem with extra steps.
- **Only measure inside the app**: impossible before the app can boot a guest,
  and it would bake presentation into the measurement path.

## References

- PRD §12.1 (benchmark methodology), §12.2 (metrics).
- `docs/BENCHMARKING.md` for the schema and commands.
- `tools/benchmark/veldroid_bench.py` for the implementation.
