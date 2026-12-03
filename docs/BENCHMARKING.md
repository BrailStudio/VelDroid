# Benchmarking

The rule from PRD §12.1: a result without context is not a result. The harness
in `tools/benchmark/veldroid_bench.py` enforces that rule before any Android boot
exists, so the first boot produces evidence that can still be compared a year
later.

It is standard-library Python. It does not need a GPU, a hypervisor or a booted
guest, and it does not install anything.

## Commands

```powershell
# Prove the harness itself works and keep the synthetic record as an example
python tools/benchmark/veldroid_bench.py selftest --write benchmark-selftest.json

# Show a best-effort host snapshot (Windows reads Win32 APIs)
python tools/benchmark/veldroid_bench.py host

# Validate a stored run record
python tools/benchmark/veldroid_bench.py validate results/run-abc.json

# Compare two runs; refuses mismatched hardware/software context
python tools/benchmark/veldroid_bench.py compare results/base.json results/candidate.json
```

`compare` exits non-zero when the records come from different contexts. The
override is deliberate and loud:

```powershell
python tools/benchmark/veldroid_bench.py compare base.json candidate.json --allow-different-context
```

The output always lists the differing fields, so the comparison can be quoted
with its caveat.

## What a record contains

Schema version 1. Every field below is validated; missing context is an error,
not a default.

| Section | Fields |
| --- | --- |
| Top level | `schema_version`, `run_id`, `created_at` (ISO-8601) |
| `host.cpu` | `model`, `physical_cores`, `logical_cores`, optional `detection_notes` |
| `host` | `ram_bytes`, `windows.major`, `windows.build`, `windows.edition` |
| `host.gpu` | `name`, `vendor`, `driver_version` |
| `emulator` | `veldroid_commit`, `qemu_version`, `accelerator` (`whpx`/`tcg`), `renderer`, `renderer_hardware_accelerated`, `renderer_validated` |
| `guest` | `image_version`, `android_api_level` |
| `settings` | `width`, `height`, `dpi`, `fps_cap` (30/60/90/120/144), `preset` (`low`/`medium`/`high`/`custom`) |
| `measurement` | `status` (`self_test`/`measured`), `sample_count`, `duration_seconds`, `average_fps`, `one_percent_low_fps`, `p99_frame_time_ms`, `worst_frame_time_ms`, `frame_times_ms`, `frame_time_histogram` |

`host.windows.build` below 19041 is rejected: that is the Windows 10 2004
baseline in the PRD.

The live Windows probe reads the CPU name, physical/logical core counts
(`GetLogicalProcessorInformationEx`), RAM (`GlobalMemoryStatusEx`), GPU
description and driver version from the display class registry key, and the
Windows build from the registry. It does not shell out to `wmic`, so it is not
affected by localization or deprecation. Fields it cannot read are left empty and
then fail validation rather than being invented.

On non-Windows hosts the probe reports `physical_cores: 0` with an explicit note,
because VelDroid is a Windows product and a Linux record would not be comparable.
The deterministic self-test does not use the live probe.

## Statistics

- **Average FPS** comes from summed frame times, not from an average of instant
  FPS values.
- **1% low** is the FPS equivalent of the mean of the slowest 1% of frames. It is
  intentionally pessimistic and keeps spikes visible.
- **Histogram buckets** are fixed at `<=8`, `<=12`, `<=16.7`, `<=20`, `<=25`,
  `<=33.4`, `<=50`, `<=66.7`, `<=100` and `>100` milliseconds. Changing them
  requires a schema version bump because old records would stop being
  comparable.

A capture shorter than 120 frames is accepted with a warning: the 1% low is not
stable at that size.

## What the harness does not do yet

- It does not measure frame times itself. In Milestone 1 it validates and stores
  timings from the capture tool; wiring it to the graphics bridge is Milestone 3
  work (issue #13).
- It does not measure GPU utilisation or guest CPU. Those need the status channel
  (issue #10) and the graphics path.
- It does not decide whether a result is "good". It records what happened.

Anything recorded with `renderer_hardware_accelerated: false` is software
rendering and is labelled as such. A `tcg` record is compatibility data, not a
gaming configuration.

## CI

`ci.yml` runs the self-test and the unit tests on every push. They are
deterministic and need no hardware, so a broken schema or a broken comparison
guard fails the build before it can corrupt the results archive.
