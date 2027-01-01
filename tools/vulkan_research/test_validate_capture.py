"""Offline negative fixtures for measured Vulkan capture consumers."""

import contextlib
import csv
import io
import json
from pathlib import Path
import tempfile
import unittest

import audit_stationary
import validate_capture
import replay_timing
import verify_proof


# Builds measured-capture fixtures and exercises validation, proof, pacing, and historical-audit refusals.
class MeasuredCaptureTests(unittest.TestCase):
    # Creates a temporary capture directory and writes the default two-frame measured triple.
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.dir = Path(self.temp.name)
        self.write()

    # Writes matching two-row timing/replay CSVs and a log with start, markers, pacing, and completion records at engine base 100.
    def write(self, sim=(), engine_base=100):
        stem = "r4_static_20261231_000000"
        self.replay = self.dir / f"{stem}.csv"
        self.timing = self.dir / f"{stem}.timing.csv"
        markers = ("seg:still", "seg_end")
        timing_rows = []
        replay_rows = []
        for index, marker in enumerate(markers):
            timing_rows.append({
                "engine_frame": str(engine_base + index), "replay_frame": str(index),
                "play_frame": str(index), "frame_ms": str(10 + index),
                "seg_name": "still" if index == 0 else "", "marker": marker,
                "flash": "0", "zoomed": "1" if index == 0 else "0",
                "last_sample": "1" if index == 1 else "0",
            })
            replay_rows.append({
                "frame": str(index), "t_ms": str(index * 10), "dt": "0.01",
                "zoom": "1" if index == 0 else "0", "z": "0", "pip": "0",
                "in_dx": "0", "in_dy": "0", "cam_yaw": "0", "cam_pitch": "0",
                "actions": "", "marker": marker,
            })
        for path, columns, rows in ((self.timing, replay_timing.TIMING_COLUMNS, timing_rows),
                                    (self.replay, replay_timing.VULKAN_REPLAY_COLUMNS, replay_rows)):
            with path.open("w", encoding="utf-8", newline="") as stream:
                writer = csv.DictWriter(stream, fieldnames=columns, lineterminator="\n")
                writer.writeheader()
                writer.writerows(rows)
        lines = list(sim)
        lines.append(f"immersion_replay: start r4_static.imr csv={self.replay}")
        lines += [f"immersion_replay: marker {marker} frame={index}"
                  for index, marker in enumerate(markers)]
        lines += ["[31.12.26 16:04:34.263] [57448] immersion_timing_pacing: "
                  "present_samples=2 max_fps_lock=0 vsync_frames=0 vulkan_frames=0",
                  f"immersion_timing: done frames=2 csv={self.timing}",
                  f"immersion_replay: done frames=2 csv={self.replay}"]
        (self.dir / "game.log").write_text("\n".join(lines) + "\n", encoding="utf-8")

    # Deletes all fixture files and regenerates the default triple with optional simulation lines and engine base.
    def reset(self, sim=(), engine_base=100):
        for path in self.dir.iterdir():
            path.unlink()
        self.write(sim, engine_base)

    # Requires the fixed Vulkan schema, two replay rows with pip/z zero, and a unique engine-frame 101 proof row with play_frame 1 and zoomed 0.
    def test_fixed_vulkan_schema_and_proof_row(self):
        measured = validate_capture.validate_capture(self.dir)
        self.assertEqual(len(measured["timing_rows"]), 2)
        self.assertEqual([row["pip"] for row in measured["replay_rows"]], ["0", "0"])
        self.assertEqual([row["z"] for row in measured["replay_rows"]], ["0", "0"])
        timing, replay, _, row = verify_proof.measured_replay_row(self.dir, 101)
        self.assertEqual((timing, replay), (self.timing, self.replay))
        self.assertEqual((row["play_frame"], row["zoomed"]), ("1", "0"))
        with self.assertRaisesRegex(ValueError, "engine frame 999"):
            verify_proof.measured_replay_row(self.dir, 999)

    # Requires mailbox/uncapped pacing and rejects missing evidence, FPS lock, VSync, sample mismatch, missing initial mode, or FIFO mode in both consumers.
    def test_live_capture_and_proof_require_uncapped_pacing(self):
        log = self.dir / "game.log"
        dxgi_lines = log.read_text(encoding="utf-8").splitlines()
        native_lines = [
            "[31.12.26 16:02:58.869] [95536] R5VK game vkwsi: swapchain "
            "2560x1440 VK_FORMAT_B8G8R8A8_UNORM VK_PRESENT_MODE_MAILBOX_KHR images=3 retired=0",
            *(line.replace("vulkan_frames=0", "vulkan_frames=2") for line in dxgi_lines),
        ]
        log.write_text("\n".join(native_lines) + "\n", encoding="utf-8")
        _, _, measured, _ = verify_proof.measured_replay_row(self.dir, 100)
        self.assertEqual(measured["log"]["pacing"]["vulkan_modes"], ["VK_PRESENT_MODE_MAILBOX_KHR"])

        cases = (
            ([line for line in dxgi_lines if "immersion_timing_pacing:" not in line],
             "missing frame pacing evidence"),
            ([line.replace("max_fps_lock=0", "max_fps_lock=60") for line in dxgi_lines],
             "FPS lock active"),
            ([line.replace("vsync_frames=0", "vsync_frames=1") for line in dxgi_lines],
             "DXGI VSync active"),
            ([line.replace("present_samples=2", "present_samples=1") for line in dxgi_lines],
             "sample count does not match"),
            (native_lines[1:], "missing initial Vulkan present mode evidence"),
            ([line.replace("VK_PRESENT_MODE_MAILBOX_KHR", "VK_PRESENT_MODE_FIFO_KHR")
              for line in native_lines], "Vulkan present mode is capped"),
        )
        for lines, message in cases:
            with self.subTest(message=message):
                log.write_text("\n".join(lines) + "\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, message):
                    validate_capture.validate_capture(self.dir)
                with self.assertRaisesRegex(ValueError, message):
                    verify_proof.measured_replay_row(self.dir, 100)

    # Rejects an extra normal CSV and any route CSV as ambiguous measured inputs.
    def test_proof_rejects_ambiguous_csvs(self):
        extra = self.dir / "extra.csv"
        extra.write_text("extra\n")
        with self.assertRaisesRegex(ValueError, "exactly one normal replay CSV"):
            verify_proof.measured_replay_row(self.dir, 100)
        extra.unlink()
        (self.dir / "extra.route.csv").write_text("route\n")
        with self.assertRaisesRegex(ValueError, "route CSV"):
            verify_proof.measured_replay_row(self.dir, 100)

    # Requires ten missing, empty, malformed, partial, stale, historical, route, duplicate, non-sibling, and truncated fixtures to fail with specific diagnostics.
    def test_fail_closed_negative_fixtures(self):
        cases = {
            "missing normal": (lambda: self.replay.unlink(), "exactly one normal replay CSV"),
            "empty timing": (lambda: self.timing.write_bytes(b""), "empty CSV"),
            "malformed header": (lambda: self.replay.write_text(
                self.replay.read_text().replace(",z,pip,", ",z,", 1)), "expected header"),
            "partial rows": (lambda: self.timing.write_text(
                "\n".join(self.timing.read_text().splitlines()[:-1]) + "\n"), "row counts"),
            "stale marker": (lambda: (self.dir / "game.log").write_text(
                (self.dir / "game.log").read_text().replace("marker seg_end frame=1",
                                                             "marker seg_end frame=0")),
                             "marker frames"),
            "historical bench": (lambda: (self.dir / "old.bench.csv").write_text("old\n"),
                                 "historical bench CSV"),
            "route CSV": (lambda: (self.dir / "old.route.csv").write_text("old\n"), "route CSV"),
            "second timing": (lambda: (self.dir / "second.timing.csv").write_text("second\n"),
                              "exactly one normal replay CSV"),
            "non-sibling": (lambda: self.replay.rename(self.dir / "other.csv"), "not siblings"),
            "truncated": (lambda: self.timing.write_bytes(self.timing.read_bytes().rstrip(b"\n")),
                          "truncated CSV"),
        }
        for name, (mutate, message) in cases.items():
            with self.subTest(name):
                self.reset()
                mutate()
                with self.assertRaisesRegex(ValueError, message):
                    validate_capture.validate_capture(self.dir)

    SIM_REFERENCE_START = ("immersion_sim: reference start tick=359 dev_frame={0} "
                           "ms=13590 rng_reseeded=1 physics_remainder_reset=1")

    # Accepts one well-formed immersion_sim reference start whose dev_frame matches the first timing engine frame.
    def test_reference_run_matches_first_engine_frame(self):
        self.reset(sim=[self.SIM_REFERENCE_START.format(100)])
        measured = validate_capture.validate_capture(self.dir)
        self.assertEqual(len(measured["timing_rows"]), 2)

    # Rejects timing engine frames shifted to 102 when the reference start declares dev_frame 100.
    def test_swapped_timing_csv_rejected(self):
        # Foreign timing bytes (engine frames shifted, as when another run's timing
        # CSV is copied over this one) must not validate against this run's log.
        self.reset(sim=[self.SIM_REFERENCE_START.format(100)], engine_base=102)
        with self.assertRaisesRegex(ValueError,
                                    "reference start dev_frame=100 does not match "
                                    "first timing engine_frame=102"):
            validate_capture.validate_capture(self.dir)

    # Rejects reference start dev_frame 387 when timing begins at engine frame 100.
    def test_reference_start_log_mismatch_rejected(self):
        self.reset(sim=[self.SIM_REFERENCE_START.format(387)])
        with self.assertRaisesRegex(ValueError, "reference start dev_frame=387"):
            validate_capture.validate_capture(self.dir)

    # Rejects a reference start missing tick, RNG, and physics-reset fields.
    def test_malformed_reference_start_rejected(self):
        self.reset(sim=["immersion_sim: reference start tick=359 dev_frame=100"])
        with self.assertRaisesRegex(ValueError, "malformed immersion_sim reference start line"):
            validate_capture.validate_capture(self.dir)

    # Rejects two immersion_sim reference start lines instead of choosing one.
    def test_duplicate_reference_start_rejected(self):
        self.reset(sim=[self.SIM_REFERENCE_START.format(100)] * 2)
        with self.assertRaisesRegex(ValueError, "exactly one immersion_sim reference start line"):
            validate_capture.validate_capture(self.dir)

    # Accepts a fixed-clock simulation request without a reference start line.
    def test_non_reference_sim_run_supported(self):
        self.reset(sim=["immersion_sim: requested (fixed simulation clock for replays with fixed_dt)",
                        "immersion_sim: clock start base_ms=10000 dt=0.010000 settle_frames=300 "
                        "flash_frames=10 seed=1372635404"])
        measured = validate_capture.validate_capture(self.dir)
        self.assertEqual(len(measured["timing_rows"]), 2)

    # Requires measured timing to raise HistoricalMetricsUnavailable and unequal historical evidence to fail the pin comparison.
    def test_measured_proof_cannot_match_historical_pin(self):
        measured = {"stages": [], "cold": {"measured_timing": True}, "warm": {}}
        with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
            verify_proof.check_pin(measured, {"stages": []})
        historical = {"stages": [], "cold": {}, "warm": {}}
        with self.assertRaisesRegex(ValueError, "evidence differs from pin"):
            verify_proof.check_pin(historical, {"stages": []})

    # Requires measured inputs without bench CSV to be unavailable, an empty directory to report found 0, one bench CSV to pass, and two to report found 2.
    def test_historical_audit_requires_bench_csv(self):
        with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
            audit_stationary.historical_bench(self.dir)
        for path in self.dir.iterdir():
            path.unlink()
        with self.assertRaisesRegex(ValueError, "found 0"):
            audit_stationary.historical_bench(self.dir)
        bench = self.dir / "one.bench.csv"
        bench.write_text("one\n")
        self.assertEqual(audit_stationary.historical_bench(self.dir), bench)
        (self.dir / "two.bench.csv").write_text("two\n")
        with self.assertRaisesRegex(ValueError, "found 2"):
            audit_stationary.historical_bench(self.dir)

    # Requires validate_capture.main to return 0 and print two frames plus nonempty historical exclusions as JSON.
    def test_cli_reports_measured_exclusions(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            self.assertEqual(validate_capture.main([str(self.dir)]), 0)
        report = json.loads(output.getvalue())
        self.assertEqual(report["frames"], 2)
        self.assertTrue(report["historical_exclusions"])


if __name__ == "__main__":
    unittest.main()
