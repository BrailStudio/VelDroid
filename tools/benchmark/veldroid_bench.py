#!/usr/bin/env python3
"""VelDroid benchmark harness.

Milestone 1 requires a fixed result schema and a comparability guard *before*
the first Android boot, so numbers from different machines never get mixed.

Standard library only. The harness records and validates measurements; it does
not measure GPU frame times by itself yet (that arrives with the graphics
bridge in Milestone 3).
"""

from __future__ import annotations

import argparse
import json
import math
import os
import platform
import struct
import sys
import time
import uuid
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
TOOL_VERSION = "0.1.0"

EXIT_OK = 0
EXIT_INVALID = 1
EXIT_USAGE = 2

VALID_ACCELERATORS = {"whpx", "tcg"}
VALID_PRESETS = {"low", "medium", "high", "custom"}
VALID_FPS_CAPS = {30, 60, 90, 120, 144}
VALID_STATUSES = {"self_test", "measured"}

CONTEXT_PATHS = (
    "host.cpu.model",
    "host.gpu.name",
    "host.gpu.driver_version",
    "host.windows.build",
    "emulator.qemu_version",
    "emulator.accelerator",
    "emulator.renderer",
    "guest.image_version",
    "guest.android_api_level",
    "settings.width",
    "settings.height",
    "settings.fps_cap",
)


class ValidationError(ValueError):
    """Raised when a run record is not fit to store or compare."""


HISTOGRAM_BUCKETS_MS: tuple[tuple[float, str], ...] = (
    (8.0, "<=8ms"),
    (12.0, "<=12ms"),
    (16.7, "<=16.7ms"),
    (20.0, "<=20ms"),
    (25.0, "<=25ms"),
    (33.4, "<=33.4ms"),
    (50.0, "<=50ms"),
    (66.7, "<=66.7ms"),
    (100.0, "<=100ms"),
)


@dataclass(frozen=True)
class FrameStats:
    sample_count: int
    duration_seconds: float
    average_fps: float
    one_percent_low_fps: float
    p99_frame_time_ms: float
    worst_frame_time_ms: float


def _get(data: dict[str, Any], path: str, default: Any = None) -> Any:
    current: Any = data
    for part in path.split("."):
        if not isinstance(current, dict) or part not in current:
            return default
        current = current[part]
    return current


def _non_empty_str(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _positive_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool) and value > 0


def _positive_number(value: Any) -> bool:
    return (
        isinstance(value, (int, float))
        and not isinstance(value, bool)
        and math.isfinite(value)
        and value > 0
    )


def compute_stats(frame_times_ms: list[float]) -> FrameStats:
    """Compute FPS statistics from per-frame durations in milliseconds.

    The 1% low is the FPS equivalent of the mean of the slowest 1% of frames,
    which is the convention used by most frame-time tools. It is intentionally
    pessimistic: it reports frame-time spikes instead of hiding them.
    """

    values = [float(value) for value in frame_times_ms]
    if not values:
        raise ValidationError("frame_times_ms must contain at least one sample")
    for value in values:
        if not math.isfinite(value) or value <= 0:
            raise ValidationError("frame times must be finite and greater than zero")

    total_ms = sum(values)
    average_fps = 1000.0 * len(values) / total_ms

    slowest_first = sorted(values, reverse=True)
    cutoff = max(1, math.ceil(len(slowest_first) * 0.01))
    slowest = slowest_first[:cutoff]
    one_percent_low_fps = 1000.0 * len(slowest) / sum(slowest)
    p99_index = min(len(slowest_first) - 1, cutoff - 1)

    return FrameStats(
        sample_count=len(values),
        duration_seconds=total_ms / 1000.0,
        average_fps=average_fps,
        one_percent_low_fps=one_percent_low_fps,
        p99_frame_time_ms=slowest_first[p99_index],
        worst_frame_time_ms=slowest_first[0],
    )


def compute_histogram(frame_times_ms: list[float]) -> list[dict[str, Any]]:
    """Bucket frame times so spikes stay visible in a stored record.

    Fixed buckets are deliberate: changing them would make historical records
    silently incomparable. A new bucket set means a schema version bump.
    """

    counts = [0] * (len(HISTOGRAM_BUCKETS_MS) + 1)
    for value in frame_times_ms:
        duration = float(value)
        if not math.isfinite(duration) or duration <= 0:
            raise ValidationError("frame times must be finite and greater than zero")
        for index, (upper_bound, _) in enumerate(HISTOGRAM_BUCKETS_MS):
            if duration <= upper_bound:
                counts[index] += 1
                break
        else:
            counts[-1] += 1

    histogram = [
        {"bucket": label, "count": counts[index]}
        for index, (_, label) in enumerate(HISTOGRAM_BUCKETS_MS)
    ]
    histogram.append({"bucket": ">100ms", "count": counts[-1]})
    return histogram


def validate_run(data: Any) -> tuple[list[str], list[str]]:
    """Return (errors, warnings). Empty errors means the record is usable."""

    errors: list[str] = []
    warnings: list[str] = []

    if not isinstance(data, dict):
        return ["run record must be a JSON object"], warnings

    if data.get("schema_version") != SCHEMA_VERSION:
        errors.append(f"schema_version must be {SCHEMA_VERSION}")

    if not _non_empty_str(data.get("run_id")):
        errors.append("run_id must be a non-empty string")

    created = data.get("created_at")
    if _non_empty_str(created):
        try:
            datetime.fromisoformat(str(created).replace("Z", "+00:00"))
        except ValueError:
            errors.append("created_at must be an ISO-8601 timestamp")
    else:
        errors.append("created_at must be an ISO-8601 timestamp")

    cpu_model = _get(data, "host.cpu.model")
    if not _non_empty_str(cpu_model):
        errors.append("host.cpu.model is required")

    logical = _get(data, "host.cpu.logical_cores")
    physical = _get(data, "host.cpu.physical_cores")
    if not _positive_int(logical):
        errors.append("host.cpu.logical_cores must be a positive integer")
    if not _positive_int(physical):
        errors.append("host.cpu.physical_cores must be a positive integer")
    elif _positive_int(logical) and physical > logical:
        errors.append("host.cpu.physical_cores cannot exceed logical_cores")

    if not _positive_int(_get(data, "host.ram_bytes")):
        errors.append("host.ram_bytes must be a positive integer")

    build = _get(data, "host.windows.build")
    if not _positive_int(build):
        errors.append("host.windows.build must be a positive integer")
    elif build < 19041:
        errors.append(
            f"host.windows.build ({build}) predates the supported "
            "Windows 10 2004 baseline (19041)"
        )

    if not _non_empty_str(_get(data, "host.gpu.name")):
        errors.append("host.gpu.name is required")
    if not _non_empty_str(_get(data, "host.gpu.driver_version")):
        errors.append("host.gpu.driver_version is required for a comparable result")
    if not _non_empty_str(_get(data, "host.gpu.vendor")):
        warnings.append("host.gpu.vendor is missing; vendor comparisons will be unreliable")

    accelerator = _get(data, "emulator.accelerator")
    if accelerator not in VALID_ACCELERATORS:
        errors.append(f"emulator.accelerator must be one of {sorted(VALID_ACCELERATORS)}")
    elif accelerator == "tcg":
        warnings.append(
            "TCG measurements are compatibility data, not a gaming configuration"
        )

    for key in ("veldroid_commit", "qemu_version", "renderer"):
        if not _non_empty_str(_get(data, f"emulator.{key}")):
            errors.append(f"emulator.{key} is required")

    hardware_accelerated = _get(data, "emulator.renderer_hardware_accelerated")
    validated = _get(data, "emulator.renderer_validated")
    if not isinstance(hardware_accelerated, bool):
        errors.append("emulator.renderer_hardware_accelerated must be a boolean")
    if not isinstance(validated, bool):
        errors.append("emulator.renderer_validated must be a boolean")
    if hardware_accelerated is True and validated is False:
        warnings.append(
            "renderer claims GPU acceleration but is not validated; label it as unvalidated"
        )
    if hardware_accelerated is False and isinstance(validated, bool):
        warnings.append("software renderer recorded; no GPU acceleration was used")

    for key in ("image_version", "android_api_level"):
        if not _non_empty_str(_get(data, f"guest.{key}")):
            errors.append(f"guest.{key} is required")

    for key in ("width", "height"):
        if not _positive_int(_get(data, f"settings.{key}")):
            errors.append(f"settings.{key} must be a positive integer")
    if _get(data, "settings.fps_cap") not in VALID_FPS_CAPS:
        errors.append(f"settings.fps_cap must be one of {sorted(VALID_FPS_CAPS)}")
    if _get(data, "settings.preset") not in VALID_PRESETS:
        errors.append(f"settings.preset must be one of {sorted(VALID_PRESETS)}")

    status = _get(data, "measurement.status")
    if status not in VALID_STATUSES:
        errors.append(f"measurement.status must be one of {sorted(VALID_STATUSES)}")
    if status == "self_test":
        warnings.append("this record is a harness self-test, not a product measurement")

    frame_times = _get(data, "measurement.frame_times_ms")
    if not isinstance(frame_times, list) or not frame_times:
        errors.append("measurement.frame_times_ms must be a non-empty array")
        return errors, warnings

    try:
        stats = compute_stats(frame_times)
    except ValidationError as error:
        errors.append(f"measurement.frame_times_ms: {error}")
        return errors, warnings

    if stats.sample_count < 120:
        warnings.append(
            f"only {stats.sample_count} frames recorded; use at least 120 for a stable 1% low"
        )

    histogram = _get(data, "measurement.frame_time_histogram")
    if not isinstance(histogram, list) or not histogram:
        errors.append("measurement.frame_time_histogram must be a non-empty array")
    elif any(
        not isinstance(entry, dict)
        or not _non_empty_str(entry.get("bucket"))
        or not isinstance(entry.get("count"), int)
        or isinstance(entry.get("count"), bool)
        or entry.get("count") < 0
        for entry in histogram
    ):
        errors.append(
            "measurement.frame_time_histogram entries must be {bucket, count} objects"
        )
    elif sum(entry["count"] for entry in histogram) != stats.sample_count:
        warnings.append(
            "measurement.frame_time_histogram does not account for every frame"
        )

    reported_avg = _get(data, "measurement.average_fps")
    if not _positive_number(reported_avg):
        errors.append("measurement.average_fps must be a positive number")
    elif abs(reported_avg - stats.average_fps) > max(0.5, stats.average_fps * 0.05):
        warnings.append(
            "measurement.average_fps disagrees with frame times by more than 5%"
        )

    reported_low = _get(data, "measurement.one_percent_low_fps")
    if not _positive_number(reported_low):
        errors.append("measurement.one_percent_low_fps must be a positive number")
    elif abs(reported_low - stats.one_percent_low_fps) > max(
        0.5, stats.one_percent_low_fps * 0.1
    ):
        warnings.append(
            "measurement.one_percent_low_fps disagrees with frame times by more than 10%"
        )

    fps_cap = _get(data, "settings.fps_cap")
    if isinstance(fps_cap, int) and stats.average_fps > fps_cap * 1.15:
        warnings.append("average FPS exceeds the configured cap; check the measurement source")

    return errors, warnings


def load_run(path: Path) -> dict[str, Any]:
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except OSError as error:
        raise ValidationError(f"cannot read {path}: {error}") from error
    except json.JSONDecodeError as error:
        raise ValidationError(f"{path} is not valid JSON: {error}") from error

    errors, _ = validate_run(data)
    if errors:
        raise ValidationError("; ".join(errors))
    return data


def compare_runs(
    baseline: dict[str, Any],
    candidate: dict[str, Any],
    allow_different_context: bool = False,
) -> dict[str, Any]:
    for label, run in (("baseline", baseline), ("candidate", candidate)):
        errors, _ = validate_run(run)
        if errors:
            raise ValidationError(f"{label} record invalid: {'; '.join(errors)}")

    differences = [
        path
        for path in CONTEXT_PATHS
        if _get(baseline, path) != _get(candidate, path)
    ]
    if differences and not allow_different_context:
        raise ValidationError(
            "results come from different contexts ("
            + ", ".join(differences)
            + "); document the difference or pass --allow-different-context"
        )

    base_avg = float(_get(baseline, "measurement.average_fps"))
    cand_avg = float(_get(candidate, "measurement.average_fps"))
    base_low = float(_get(baseline, "measurement.one_percent_low_fps"))
    cand_low = float(_get(candidate, "measurement.one_percent_low_fps"))

    def percent_delta(old: float, new: float) -> float:
        return (new - old) / old * 100.0

    return {
        "baseline_run_id": baseline.get("run_id"),
        "candidate_run_id": candidate.get("run_id"),
        "context_differences": differences,
        "same_context": not differences,
        "average_fps": {
            "baseline": base_avg,
            "candidate": cand_avg,
            "delta_percent": percent_delta(base_avg, cand_avg),
        },
        "one_percent_low_fps": {
            "baseline": base_low,
            "candidate": cand_low,
            "delta_percent": percent_delta(base_low, cand_low),
        },
    }


def _read_first(path: str) -> str:
    try:
        return Path(path).read_text(encoding="utf-8", errors="replace").strip()
    except OSError:
        return ""


def _windows_physical_cores(logical: int) -> tuple[int, str]:
    """Count physical cores with GetLogicalProcessorInformationEx.

    Win32 has no simple "physical core count" call, and `wmic` is deprecated,
    slower and localized. The API returns a packed list of variable-size
    records; only the relationship and size fields are needed to count them.
    """

    import ctypes

    relation_processor_core = 0
    get_info = ctypes.windll.kernel32.GetLogicalProcessorInformationEx
    get_info.argtypes = [
        ctypes.c_int,
        ctypes.c_void_p,
        ctypes.POINTER(ctypes.c_ulong),
    ]
    get_info.restype = ctypes.c_int

    length = ctypes.c_ulong(0)
    get_info(relation_processor_core, None, ctypes.byref(length))
    if length.value == 0:
        return logical, "physical core count unavailable; using logical count"

    buffer = ctypes.create_string_buffer(length.value)
    if not get_info(relation_processor_core, buffer, ctypes.byref(length)):
        return logical, "physical core count unavailable; using logical count"

    raw = buffer.raw[: length.value]
    offset = 0
    cores = 0
    while offset + 8 <= len(raw):
        relationship, size = struct.unpack_from("<II", raw, offset)
        if size < 8:
            break
        if relationship == relation_processor_core:
            cores += 1
        offset += size

    if cores <= 0:
        return logical, "physical core count unavailable; using logical count"
    return min(cores, logical), ""


def _windows_host() -> dict[str, Any]:
    import ctypes
    import winreg

    def registry_string(key_path: str, value: str) -> str:
        try:
            with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, key_path) as key:
                data, _ = winreg.QueryValueEx(key, value)
                return str(data).strip()
        except OSError:
            return ""

    class MemoryStatus(ctypes.Structure):
        _fields_ = [
            ("length", ctypes.c_ulong),
            ("memory_load", ctypes.c_ulong),
            ("total_phys", ctypes.c_ulonglong),
            ("avail_phys", ctypes.c_ulonglong),
            ("total_page_file", ctypes.c_ulonglong),
            ("avail_page_file", ctypes.c_ulonglong),
            ("total_virtual", ctypes.c_ulonglong),
            ("avail_virtual", ctypes.c_ulonglong),
            ("avail_extended_virtual", ctypes.c_ulonglong),
        ]

    status = MemoryStatus()
    status.length = ctypes.sizeof(MemoryStatus)
    ram_bytes = 0
    if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status)):
        ram_bytes = int(status.total_phys)

    gpu_key = (
        r"SYSTEM\CurrentControlSet\Control\Class"
        r"\{4d36e968-e325-11ce-bfc1-08002be10318}\0000"
    )
    build = registry_string(
        r"SOFTWARE\Microsoft\Windows NT\CurrentVersion", "CurrentBuildNumber"
    )
    logical = os.cpu_count() or 1
    physical, core_note = _windows_physical_cores(logical)

    cpu: dict[str, Any] = {
        "model": registry_string(
            r"HARDWARE\DESCRIPTION\System\CentralProcessor\0",
            "ProcessorNameString",
        ),
        "physical_cores": physical,
        "logical_cores": logical,
    }
    if core_note:
        cpu["detection_notes"] = core_note

    return {
        "cpu": cpu,
        "gpu": {
            "name": registry_string(gpu_key, "DriverDesc"),
            "vendor": registry_string(gpu_key, "ProviderName"),
            "driver_version": registry_string(gpu_key, "DriverVersion"),
        },
        "ram_bytes": ram_bytes,
        "windows": {
            "major": 11 if build.isdigit() and int(build) >= 22000 else 10,
            "build": int(build) if build.isdigit() else 0,
            "edition": registry_string(
                r"SOFTWARE\Microsoft\Windows NT\CurrentVersion", "ProductName"
            ),
        },
        "detected_at": datetime.now(timezone.utc).isoformat(),
        "detected_by": "veldroid_bench host (windows)",
    }


def _posix_host() -> dict[str, Any]:
    cpuinfo = _read_first("/proc/cpuinfo")
    model = ""
    for line in cpuinfo.splitlines():
        if line.lower().startswith("model name"):
            model = line.split(":", 1)[1].strip()
            break

    mem_total_kb = 0
    for line in _read_first("/proc/meminfo").splitlines():
        if line.startswith("MemTotal:"):
            mem_total_kb = int(line.split()[1])
            break

    logical = os.cpu_count() or 1
    return {
        "cpu": {
            "model": model or platform.processor() or "unknown",
            # No topology walk is implemented outside Windows; reporting the
            # logical count as "physical" would silently corrupt comparisons.
            "physical_cores": 0,
            "logical_cores": logical,
            "detection_notes": (
                "physical core count is not read on this platform; "
                "records produced here are not comparable"
            ),
        },
        "gpu": {"name": "", "vendor": "", "driver_version": ""},
        "ram_bytes": mem_total_kb * 1024,
        "windows": {"major": 0, "build": 0, "edition": platform.platform()},
        "detected_at": datetime.now(timezone.utc).isoformat(),
        "detected_by": f"veldroid_bench host ({platform.system().lower()})",
    }


def host_snapshot() -> dict[str, Any]:
    """Best-effort host description. Never fabricates values it cannot read."""

    if sys.platform == "win32":
        return _windows_host()
    return _posix_host()


def new_run(host: dict[str, Any], frame_times_ms: list[float], **overrides: Any) -> dict[str, Any]:
    stats = compute_stats(frame_times_ms)
    run: dict[str, Any] = {
        "schema_version": SCHEMA_VERSION,
        "run_id": overrides.pop("run_id", f"run-{uuid.uuid4().hex[:12]}"),
        "created_at": datetime.now(timezone.utc).isoformat(),
        "host": host,
        "emulator": {
            # Empty defaults force the caller to supply real context; the
            # validator turns an empty string into an error.
            "veldroid_commit": overrides.pop("veldroid_commit", ""),
            "qemu_version": overrides.pop("qemu_version", ""),
            "accelerator": overrides.pop("accelerator", "tcg"),
            "renderer": overrides.pop("renderer", "software"),
            "renderer_hardware_accelerated": overrides.pop(
                "renderer_hardware_accelerated", False
            ),
            "renderer_validated": overrides.pop("renderer_validated", False),
        },
        "guest": {
            "image_version": overrides.pop("image_version", ""),
            "android_api_level": overrides.pop("android_api_level", ""),
        },
        "settings": {
            "width": overrides.pop("width", 1280),
            "height": overrides.pop("height", 720),
            "dpi": overrides.pop("dpi", 240),
            "fps_cap": overrides.pop("fps_cap", 60),
            "preset": overrides.pop("preset", "low"),
        },
        "measurement": {
            "status": overrides.pop("status", "self_test"),
            "sample_count": stats.sample_count,
            "duration_seconds": round(stats.duration_seconds, 3),
            "average_fps": round(stats.average_fps, 3),
            "one_percent_low_fps": round(stats.one_percent_low_fps, 3),
            "p99_frame_time_ms": round(stats.p99_frame_time_ms, 3),
            "worst_frame_time_ms": round(stats.worst_frame_time_ms, 3),
            "frame_times_ms": [round(value, 3) for value in frame_times_ms],
            "frame_time_histogram": compute_histogram(frame_times_ms),
        },
    }
    if overrides:
        run["extra"] = overrides
    return run


def _synthetic_frames(count: int = 600, target_ms: float = 1000.0 / 60.0) -> list[float]:
    frames = [target_ms] * count
    # Three long frames, enough to influence the slowest 1%.
    for index in (100, 300, 500):
        frames[index] = target_ms * 3.0
    return frames


def _cmd_validate(args: argparse.Namespace) -> int:
    path = Path(args.file)
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except OSError as error:
        print(f"cannot read {path}: {error}", file=sys.stderr)
        return EXIT_USAGE
    except json.JSONDecodeError as error:
        print(f"{path} is not valid JSON: {error}", file=sys.stderr)
        return EXIT_INVALID

    errors, warnings = validate_run(data)
    for warning in warnings:
        print(f"warning: {warning}")
    for error in errors:
        print(f"error: {error}", file=sys.stderr)

    if errors:
        return EXIT_INVALID
    print(f"ok: {path} is a valid schema-v{SCHEMA_VERSION} run record")
    return EXIT_OK


def _cmd_compare(args: argparse.Namespace) -> int:
    try:
        baseline = load_run(Path(args.baseline))
        candidate = load_run(Path(args.candidate))
        result = compare_runs(baseline, candidate, args.allow_different_context)
    except ValidationError as error:
        print(f"error: {error}", file=sys.stderr)
        return EXIT_INVALID

    print(json.dumps(result, indent=2))
    return EXIT_OK


def _cmd_host(_: argparse.Namespace) -> int:
    print(json.dumps(host_snapshot(), indent=2))
    return EXIT_OK


def _selftest_host() -> dict[str, Any]:
    """A deterministic host so the self-test never depends on the runner."""

    return {
        "cpu": {
            "model": "VelDroid synthetic CPU",
            "physical_cores": 8,
            "logical_cores": 16,
            "detection_notes": "synthetic host used by the harness self-test",
        },
        "gpu": {
            "name": "VelDroid synthetic GPU",
            "vendor": "VelDroid",
            "driver_version": "0.0.0-synthetic",
        },
        "ram_bytes": 16 * 1024**3,
        "windows": {"major": 11, "build": 22631, "edition": "Synthetic"},
        "detected_at": datetime.now(timezone.utc).isoformat(),
        "detected_by": "veldroid_bench selftest",
    }


def _cmd_selftest(args: argparse.Namespace) -> int:
    frames = _synthetic_frames()
    stats = compute_stats(frames)
    expected_avg = 1000.0 * len(frames) / sum(frames)
    assert abs(stats.average_fps - expected_avg) < 1e-9
    assert stats.one_percent_low_fps < stats.average_fps
    assert stats.worst_frame_time_ms >= stats.p99_frame_time_ms
    assert stats.sample_count == len(frames)

    host = _selftest_host()
    run = new_run(
        host,
        frames,
        run_id="selftest",
        status="self_test",
        veldroid_commit="selftest",
        qemu_version="selftest",
        image_version="selftest",
        android_api_level="35",
        renderer="software",
        renderer_hardware_accelerated=False,
        renderer_validated=False,
    )
    errors, warnings = validate_run(run)
    assert not errors, errors
    assert any("self-test" in warning for warning in warnings)

    # The comparability guard must accept a run against itself and refuse a
    # run from a different GPU unless the caller opts in.
    same = compare_runs(run, run)
    assert same["same_context"] is True

    other_host = _selftest_host()
    other_host["gpu"]["name"] = "A different synthetic GPU"
    other = new_run(
        other_host,
        frames,
        run_id="selftest-other",
        status="self_test",
        veldroid_commit="selftest",
        qemu_version="selftest",
        image_version="selftest",
        android_api_level="35",
        renderer="software",
        renderer_hardware_accelerated=False,
        renderer_validated=False,
    )
    try:
        compare_runs(run, other)
    except ValidationError as error:
        assert "host.gpu.name" in str(error), error
    else:
        raise AssertionError("comparison across mismatched context was not refused")

    allowed = compare_runs(run, other, allow_different_context=True)
    assert allowed["same_context"] is False

    if args.write:
        output = Path(args.write)
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(json.dumps(run, indent=2) + "\n", encoding="utf-8")
        print(f"wrote synthetic run record to {output}")

    print("selftest passed")
    return EXIT_OK


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="veldroid_bench",
        description="Validate, compare and capture VelDroid benchmark records.",
    )
    parser.add_argument("--version", action="version", version=f"%(prog)s {TOOL_VERSION}")
    subparsers = parser.add_subparsers(dest="command", required=True)

    validate_parser = subparsers.add_parser("validate", help="validate a run record")
    validate_parser.add_argument("file")
    validate_parser.set_defaults(func=_cmd_validate)

    compare_parser = subparsers.add_parser("compare", help="compare two run records")
    compare_parser.add_argument("baseline")
    compare_parser.add_argument("candidate")
    compare_parser.add_argument(
        "--allow-different-context",
        action="store_true",
        help="compare across differing hardware/software context (documented explicitly)",
    )
    compare_parser.set_defaults(func=_cmd_compare)

    host_parser = subparsers.add_parser("host", help="print a best-effort host snapshot")
    host_parser.set_defaults(func=_cmd_host)

    selftest_parser = subparsers.add_parser("selftest", help="run internal checks")
    selftest_parser.add_argument(
        "--write",
        metavar="FILE",
        help="write the synthetic run record to FILE so it can be validated later",
    )
    selftest_parser.set_defaults(func=_cmd_selftest)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    raise SystemExit(main())
