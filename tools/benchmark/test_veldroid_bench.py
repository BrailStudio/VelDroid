"""Tests for the VelDroid benchmark harness.

Standard library only, so CI can run them without installing anything.
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import veldroid_bench as bench  # noqa: E402


def sample_host() -> dict:
    return {
        "cpu": {
            "model": "Test CPU",
            "physical_cores": 8,
            "logical_cores": 16,
        },
        "gpu": {
            "name": "Test GPU",
            "vendor": "Test Vendor",
            "driver_version": "1.2.3",
        },
        "ram_bytes": 16 * 1024**3,
        "windows": {"major": 11, "build": 22631, "edition": "Test"},
    }


def sample_frames(count: int = 600) -> list[float]:
    return [1000.0 / 60.0] * count


def sample_run(frames: list[float] | None = None, **overrides) -> dict:
    overrides.setdefault("status", "measured")
    overrides.setdefault("accelerator", "whpx")
    overrides.setdefault("veldroid_commit", "test-commit")
    overrides.setdefault("qemu_version", "test-qemu")
    overrides.setdefault("image_version", "test-image")
    overrides.setdefault("android_api_level", "35")
    return bench.new_run(sample_host(), frames or sample_frames(), **overrides)


class FrameStatsTests(unittest.TestCase):
    def test_uniform_frames_report_the_expected_fps(self) -> None:
        stats = bench.compute_stats(sample_frames())
        self.assertAlmostEqual(stats.average_fps, 60.0, places=6)
        self.assertAlmostEqual(stats.one_percent_low_fps, 60.0, places=6)
        self.assertAlmostEqual(stats.worst_frame_time_ms, 1000.0 / 60.0, places=6)
        self.assertEqual(stats.sample_count, 600)

    def test_spikes_lower_the_one_percent_low(self) -> None:
        frames = sample_frames()
        for index in (10, 200, 400):
            frames[index] = 100.0
        stats = bench.compute_stats(frames)
        self.assertLess(stats.one_percent_low_fps, stats.average_fps)
        self.assertEqual(stats.worst_frame_time_ms, 100.0)

    def test_single_frame_is_accepted(self) -> None:
        stats = bench.compute_stats([16.0])
        self.assertAlmostEqual(stats.average_fps, 62.5, places=6)
        self.assertEqual(stats.sample_count, 1)

    def test_empty_input_is_rejected(self) -> None:
        with self.assertRaises(bench.ValidationError):
            bench.compute_stats([])

    def test_invalid_frame_times_are_rejected(self) -> None:
        for bad in (0.0, -1.0, float("nan"), float("inf")):
            with self.subTest(value=bad):
                with self.assertRaises(bench.ValidationError):
                    bench.compute_stats([16.0, bad])


class ValidationTests(unittest.TestCase):
    def test_measured_run_is_valid(self) -> None:
        run = sample_run(
            renderer="gfxstream",
            renderer_hardware_accelerated=True,
            renderer_validated=True,
        )
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertEqual(warnings, [])

    def test_non_object_is_rejected(self) -> None:
        errors, _ = bench.validate_run(["not", "a", "run"])
        self.assertEqual(len(errors), 1)

    def test_missing_gpu_driver_is_an_error(self) -> None:
        run = sample_run()
        del run["host"]["gpu"]["driver_version"]
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("host.gpu.driver_version" in error for error in errors))

    def test_unsupported_windows_build_is_an_error(self) -> None:
        run = sample_run()
        run["host"]["windows"]["build"] = 18363
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("19041" in error for error in errors))

    def test_physical_cores_cannot_exceed_logical(self) -> None:
        run = sample_run()
        run["host"]["cpu"]["physical_cores"] = 32
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("physical_cores" in error for error in errors))

    def test_missing_frame_times_is_an_error(self) -> None:
        run = sample_run()
        run["measurement"]["frame_times_ms"] = []
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("frame_times_ms" in error for error in errors))

    def test_schema_version_must_match(self) -> None:
        run = sample_run()
        run["schema_version"] = 99
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("schema_version" in error for error in errors))

    def test_unknown_prefixed_accelerator_is_rejected(self) -> None:
        run = sample_run()
        run["emulator"]["accelerator"] = "haxm"
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("accelerator" in error for error in errors))

    def test_tcg_produces_a_compatibility_warning(self) -> None:
        run = sample_run(accelerator="tcg")
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("TCG" in warning for warning in warnings))

    def test_software_renderer_is_labelled_as_such(self) -> None:
        run = sample_run(renderer="software", renderer_hardware_accelerated=False)
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("software renderer" in warning for warning in warnings))

    def test_unvalidated_gpu_claim_produces_a_warning(self) -> None:
        run = sample_run(
            renderer="gfxstream",
            renderer_hardware_accelerated=True,
            renderer_validated=False,
        )
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("not validated" in warning for warning in warnings))

    def test_self_test_runs_are_flagged(self) -> None:
        run = sample_run(status="self_test")
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("self-test" in warning for warning in warnings))

    def test_unsupported_fps_cap_is_rejected(self) -> None:
        run = sample_run()
        run["settings"]["fps_cap"] = 75
        errors, _ = bench.validate_run(run)
        self.assertTrue(any("fps_cap" in error for error in errors))

    def test_mismatched_average_fps_warns(self) -> None:
        run = sample_run()
        run["measurement"]["average_fps"] = 1.0
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("average_fps" in warning for warning in warnings))

    def test_short_capture_warns_about_the_one_percent_low(self) -> None:
        run = sample_run(sample_frames(30))
        errors, warnings = bench.validate_run(run)
        self.assertEqual(errors, [])
        self.assertTrue(any("120" in warning for warning in warnings))

    def test_histogram_accounts_for_every_frame(self) -> None:
        run = sample_run()
        histogram = run["measurement"]["frame_time_histogram"]
        self.assertEqual(
            sum(entry["count"] for entry in histogram), len(sample_frames())
        )

    def test_histogram_buckets_keep_long_frames_visible(self) -> None:
        frames = sample_frames()
        frames[0] = 250.0
        run = sample_run(frames)
        last = run["measurement"]["frame_time_histogram"][-1]
        self.assertEqual(last["bucket"], ">100ms")
        self.assertEqual(last["count"], 1)

    def test_missing_histogram_is_an_error(self) -> None:
        run = sample_run()
        del run["measurement"]["frame_time_histogram"]
        errors, _ = bench.validate_run(run)
        self.assertTrue(
            any("frame_time_histogram" in error for error in errors)
        )

    def test_malformed_histogram_is_an_error(self) -> None:
        run = sample_run()
        run["measurement"]["frame_time_histogram"] = [{"bucket": "<=8ms"}]
        errors, _ = bench.validate_run(run)
        self.assertTrue(
            any("frame_time_histogram" in error for error in errors)
        )


class ComparisonTests(unittest.TestCase):
    def test_same_context_is_comparable(self) -> None:
        baseline = sample_run(run_id="baseline")
        candidate = sample_run(run_id="candidate")
        result = bench.compare_runs(baseline, candidate)
        self.assertTrue(result["same_context"])
        self.assertEqual(result["context_differences"], [])
        self.assertAlmostEqual(result["average_fps"]["delta_percent"], 0.0)

    def test_different_gpu_is_refused(self) -> None:
        baseline = sample_run(run_id="baseline")
        candidate = sample_run(run_id="candidate")
        candidate["host"]["gpu"]["name"] = "Another GPU"
        with self.assertRaises(bench.ValidationError) as context:
            bench.compare_runs(baseline, candidate)
        self.assertIn("host.gpu.name", str(context.exception))

    def test_explicit_override_records_the_difference(self) -> None:
        baseline = sample_run(run_id="baseline")
        candidate = sample_run(run_id="candidate")
        candidate["host"]["gpu"]["driver_version"] = "9.9.9"
        result = bench.compare_runs(
            baseline, candidate, allow_different_context=True
        )
        self.assertFalse(result["same_context"])
        self.assertEqual(result["context_differences"], ["host.gpu.driver_version"])

    def test_slower_candidate_has_a_negative_delta(self) -> None:
        baseline = sample_run(run_id="baseline")
        slower = list(sample_frames())
        for index in (0, 100, 200):
            slower[index] *= 4.0
        candidate = sample_run(slower, run_id="candidate")
        result = bench.compare_runs(baseline, candidate)
        self.assertLess(result["average_fps"]["delta_percent"], 0.0)

    def test_invalid_record_cannot_be_compared(self) -> None:
        baseline = sample_run(run_id="baseline")
        candidate = sample_run(run_id="candidate")
        candidate["schema_version"] = 999
        with self.assertRaises(bench.ValidationError):
            bench.compare_runs(baseline, candidate)


class SelfTestTests(unittest.TestCase):
    def test_deterministic_selftest_host_produces_a_valid_run(self) -> None:
        run = bench.new_run(
            bench._selftest_host(),
            bench._synthetic_frames(),
            run_id="selftest",
            status="self_test",
            veldroid_commit="selftest",
            qemu_version="selftest",
            image_version="selftest",
            android_api_level="35",
        )
        errors, _ = bench.validate_run(run)
        self.assertEqual(errors, [])

    def test_selftest_command_passes(self) -> None:
        self.assertEqual(bench.main(["selftest"]), bench.EXIT_OK)

    def test_selftest_can_write_a_valid_record(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "records" / "selftest.json"
            self.assertEqual(
                bench.main(["selftest", "--write", str(output)]), bench.EXIT_OK
            )
            record = bench.load_run(output)
            self.assertEqual(record["measurement"]["status"], "self_test")
            self.assertEqual(record["schema_version"], bench.SCHEMA_VERSION)


if __name__ == "__main__":
    unittest.main()
