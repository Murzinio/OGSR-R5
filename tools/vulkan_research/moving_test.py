"""Offline tests for moving.py. Run: python -B tools/vulkan_research/moving_test.py"""
import contextlib
import csv
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest import mock

import moving
import verify_proof

VS = "a" * 64
PS = "b" * 64
REAL_LOG = Path("E:/Build/r4-p3-freshmotion-6674fe592/LM192/game.log")


def provenance(vs=VS, ps=PS, cache="miss"):
    rows = ["vkproof1\t" + "c" * 64]
    for name, profile, code in (("deffer_impl_flat_d", "vs_5_0", vs), ("deffer_impl_flat_d", "ps_5_0", ps)):
        rows += [f"stage\t{name}\tmain\t{profile}\t8", f"source\tx\t{'d' * 64}", "macro\tA\t1",
                 f"preprocessed\t{'e' * 64}", f"{cache}\t{code}"]
    return "\n".join(rows) + "\n"


def make_run(**changes):
    run = dict(moving=True, ordinal=0, offset=64, exit_code=0, lens_trace=False, expect_vs=None,
               expect_ps=None, arguments=moving.expected_arguments(64), imr_sha256=moving.IMR_SHA256,
               profile_sha256=moving.PROFILE_SHA256, save_sha256=moving.SAVE_SHA256, exe_sha256="f" * 64)
    run.update(changes)
    return run


@contextlib.contextmanager
def isolated_compiler(drift=False):
    """Fixture compiler binaries and pin, so tests never read the system D3D compiler.

    moving.verify pins sha256(verify_proof.COMPILER/FXC) against the opaque_proof.json
    next to moving.py, and the installed system compiler drifts independently of that
    pin. Patch the compiler paths and the pin location to fixtures; drift=True makes
    the fixture pin disagree with the fixture compiler on purpose.
    """
    with tempfile.TemporaryDirectory() as raw:
        fixture = Path(raw)
        compiler = fixture / "d3dcompiler_47.dll"
        fxc = fixture / "fxc.exe"
        compiler.write_bytes(b"fixture d3dcompiler_47.dll\n")
        fxc.write_bytes(b"fixture fxc.exe\n")
        pin = {"compiler": hashlib.sha256(compiler.read_bytes()).hexdigest(),
               "fxc": hashlib.sha256(fxc.read_bytes()).hexdigest(),
               "stages": []}
        if drift:
            pin["compiler"] = "0" * 64
        (fixture / "opaque_proof.json").write_text(json.dumps(pin), encoding="utf-8")
        with mock.patch.object(verify_proof, "COMPILER", compiler), \
                mock.patch.object(verify_proof, "FXC", fxc), \
                mock.patch.object(moving, "__file__", str(fixture / "moving.py")):
            yield


class VerifyTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.dir = Path(self.temp.name)
        self.write()

    def write(self, run=None, prov=None):
        d = self.dir
        (d / "run.json").write_text(json.dumps(run or make_run()))
        stem = "r5_motion_20261213_000000"
        self.replay = d / (stem + ".csv")
        self.timing = d / (stem + ".timing.csv")
        markers = ("seg:still", "seg_end")
        timing_rows = []
        replay_rows = []
        for index, marker in enumerate(markers):
            timing_rows.append({
                "engine_frame": str(100 + index), "replay_frame": str(index),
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
        for path, columns, rows in ((self.timing, moving.replay_timing.TIMING_COLUMNS, timing_rows),
                                    (self.replay, moving.replay_timing.REPLAY_COLUMNS, replay_rows)):
            with path.open("w", encoding="utf-8", newline="") as stream:
                writer = csv.DictWriter(stream, fieldnames=columns)
                writer.writeheader()
                writer.writerows(rows)
        lines = [f"immersion_replay: start r5_motion.imr csv={self.replay}"]
        lines += [f"immersion_replay: marker {marker} frame={index}" for index, marker in enumerate(markers)]
        lines += ["[31.12.26 16:04:34.263] [57448] immersion_timing_pacing: "
                  "present_samples=2 max_fps_lock=0 vsync_frames=0 vulkan_frames=0",
                  f"immersion_timing: done frames=2 csv={self.timing}",
                  f"immersion_replay: done frames=2 csv={self.replay}"]
        (d / "game.log").write_text("\n".join(lines) + "\n", encoding="utf-8")
        for i, s in enumerate(moving.SUFFIXES):
            (d / f"draw.bin.{s}").write_bytes(bytes([i]) * 8)
            (d / f"draw.bin.{s}.provenance").write_text((prov or {}).get(s, provenance()))

    def report(self, ordinal=0):
        def fake(lines, archives):
            draws = [[{"archive_sha256": hashlib.sha256(archives[2 * f + v]).hexdigest()} for v in range(2)]
                     for f in range(2)]
            return {"frames": [1, 2], "ordinal": ordinal, "draws": draws, "history": {}}
        return fake

    def verify(self, **kwargs):
        with mock.patch.object(moving.motion, "analyze", self.report(kwargs.pop("ordinal", 0))):
            return moving.verify(self.dir, digest=None, require_digest=False, **kwargs)

    def test_good(self):
        result = self.verify()
        self.assertEqual((result["provenance"]["vs"], result["provenance"]["ps"]), (VS, PS))
        self.assertEqual(len(result["archives"]), 4)

    def test_main_layout_requires_two_real_main_freezes(self):
        from test_freeze import archive
        from test_motion import fixture

        self.write(make_run(capture_layout="main"))
        for suffix in ("0.pip", "1.pip"):
            (self.dir / f"draw.bin.{suffix}").unlink()
            (self.dir / f"draw.bin.{suffix}.provenance").unlink()
        for index, suffix in enumerate(moving.MAIN_SUFFIXES):
            (self.dir / f"draw.bin.{suffix}").write_bytes(archive(frame=42 + index))
        log = self.dir / "game.log"
        timing = log.read_text(encoding="utf-8")
        log.write_text(timing + fixture(main_only=True), encoding="utf-8")
        result = moving.verify(self.dir, digest=None, require_digest=False)
        self.assertEqual(result["frames"], [42, 43])
        self.assertEqual(set(result["history"]), {"main"})
        self.assertEqual(len(result["archives"]), 2)
        survey = moving.survey(fixture(main_only=True).splitlines(), main_only=True)
        self.assertEqual(survey["joint"][0]["first"], [0])
        self.assertNotIn("pip_slots", survey["frames"][0])
        log.write_text(timing + fixture(), encoding="utf-8")
        with self.assertRaises(ValueError):
            moving.verify(self.dir, digest=None, require_digest=False)
        log.write_text(timing + fixture(main_only=True), encoding="utf-8")
        (self.dir / "draw.bin.1.main").unlink()
        with self.assertRaisesRegex(ValueError, "output file set"):
            moving.verify(self.dir, digest=None, require_digest=False)

    def test_expected_pair(self):
        self.write(make_run(expect_vs=VS, expect_ps=PS))
        self.verify(expect_vs=VS, expect_ps=PS)
        self.write(make_run(expect_vs="1" * 64, expect_ps=PS))
        with self.assertRaisesRegex(ValueError, "not the requested pair"):
            self.verify(expect_vs="1" * 64, expect_ps=PS)

    def test_expected_hashes_must_match_launch(self):
        with self.assertRaisesRegex(ValueError, "differ from launch"):
            self.verify(expect_vs=VS, expect_ps=PS)
        with self.assertRaisesRegex(ValueError, "both or neither"):
            self.verify(expect_vs=VS)

    def test_wrong_ordinal(self):
        with self.assertRaisesRegex(ValueError, "ordinal differs"):
            self.verify(ordinal=3)

    def test_rejections(self):
        cases = {
            "moving": make_run(moving=False), "exit": make_run(exit_code=1),
            "offset": make_run(offset=101, arguments=moving.expected_arguments(101)),
            "args": make_run(arguments=moving.expected_arguments(64) + " -extra"),
            "imr": make_run(imr_sha256="0" * 64), "profile": make_run(profile_sha256="0" * 64),
            "ordinal": make_run(ordinal=-1), "trace": make_run(lens_trace="yes"),
        }
        for name, run in cases.items():
            with self.subTest(name):
                self.write(run)
                with self.assertRaises(ValueError):
                    self.verify()

    def test_lens_trace_arguments(self):
        # A historical run.json that recorded the retired flag stays verifiable...
        historical = moving.expected_arguments(64).replace(" -r4_draw_capture",
                                                           " -r4_lens_trace -r4_draw_capture", 1)
        self.assertIn("-r4_lens_trace", historical)
        self.write(make_run(lens_trace=True, arguments=historical))
        self.verify()
        # ...but the current launcher never produces the dead flag, and a record whose
        # arguments carry it without the historical lens_trace field is refused.
        self.assertNotIn("-r4_lens_trace", moving.expected_arguments(64))
        self.write(make_run(arguments=historical))
        with self.assertRaisesRegex(ValueError, "unexpected arguments"):
            self.verify()

    def test_file_set(self):
        (self.dir / "extra.bin").write_bytes(b"x")
        with self.assertRaisesRegex(ValueError, "file set"):
            self.verify()
        (self.dir / "extra.bin").unlink()
        (self.dir / "draw.bin.0.main.provenance").unlink()
        with self.assertRaises(ValueError):
            self.verify()

    def test_second_timing_csv(self):
        (self.dir / "r5_motion_20261213_000001.timing.csv").write_text("y\n")
        with self.assertRaisesRegex(ValueError, "timing CSV"):
            self.verify()

    def test_complete_measured_triple_is_required(self):
        self.replay.unlink()
        with self.assertRaisesRegex(ValueError, "normal replay CSV"):
            self.verify()
        self.write()
        self.timing.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "empty CSV"):
            self.verify()

    def test_moving_proof_rejects_missing_or_capped_pacing(self):
        log = self.dir / "game.log"
        lines = log.read_text(encoding="utf-8").splitlines()
        cases = (
            ([line for line in lines if "immersion_timing_pacing:" not in line],
             "missing frame pacing evidence"),
            ([line.replace("max_fps_lock=0", "max_fps_lock=60") for line in lines],
             "FPS lock active"),
        )
        for modified, message in cases:
            with self.subTest(message=message):
                log.write_text("\n".join(modified) + "\n", encoding="utf-8")
                with self.assertRaisesRegex(ValueError, message):
                    self.verify()

    def test_provenance_mismatch(self):
        self.write(prov={"1.pip": provenance(ps="9" * 64)})
        with self.assertRaisesRegex(ValueError, "differs across"):
            self.verify()

    def test_cache_state_may_differ(self):
        self.write(prov={"1.main": provenance(cache="hit")})
        self.assertEqual(self.verify()["provenance"]["cache"][3], ["hit", "hit"])

    def test_bad_provenance(self):
        for text in ("", "vkproof1\tzz\n", provenance().replace("ps_5_0", "xs_5_0"), provenance()[:-80]):
            with self.subTest(text[:20]):
                with self.assertRaises(ValueError):
                    moving.provenance_stages(text)

    def test_archive_hash_binding(self):
        def tampered(lines, archives):
            result = self.report()(lines, archives)
            result["draws"][0][0]["archive_sha256"] = "0" * 64
            return result
        with mock.patch.object(moving.motion, "analyze", tampered):
            with self.assertRaisesRegex(ValueError, "archive hash"):
                moving.verify(self.dir, digest=None, require_digest=False)

    def test_digest_required_and_checked(self):
        with mock.patch.object(moving.motion, "analyze", self.report()):
            with self.assertRaisesRegex(ValueError, "digest tool missing"):
                moving.verify(self.dir, digest=self.dir / "none.exe")
            exe = Path(self.temp.name + ".digest.exe")
            exe.write_bytes(b"")
            self.addCleanup(exe.unlink)
            with isolated_compiler():
                with mock.patch.object(moving, "digest_pair", return_value=(VS, PS)):
                    with self.assertRaisesRegex(ValueError, "unknown cache mode"):
                        moving.verify(self.dir, digest=exe)
                with mock.patch.object(moving, "digest_pair", return_value=(VS, "0" * 64)):
                    with self.assertRaisesRegex(ValueError, "differ from provenance"):
                        moving.verify(self.dir, digest=exe)

    def test_compiler_drift_rejected(self):
        """A compiler that drifts from the pin is rejected, whatever the system has installed."""
        with mock.patch.object(moving.motion, "analyze", self.report()):
            exe = Path(self.temp.name + ".digest.exe")
            exe.write_bytes(b"")
            self.addCleanup(exe.unlink)
            with isolated_compiler(drift=True):
                with mock.patch.object(moving, "digest_pair", return_value=(VS, PS)):
                    with self.assertRaisesRegex(ValueError, "compiler drift"):
                        moving.verify(self.dir, digest=exe)

    def test_cli_error_is_nonzero(self):
        with contextlib.redirect_stderr(io.StringIO()) as err:
            self.assertEqual(moving.main(["verify", str(self.dir / "missing")]), 1)
        self.assertIn("error:", err.getvalue())


@unittest.skipUnless(REAL_LOG.is_file(), "published DX12 motion log not present")
class SurveyTests(unittest.TestCase):
    def test_real_log(self):
        with REAL_LOG.open(encoding="utf-8") as stream:
            result = moving.survey(stream)
        self.assertEqual([r["frame"] for r in result["frames"]], [1022, 1023])
        for frame in result["frames"]:
            self.assertEqual(sum(g["count"] for g in frame["groups"]) + frame["fallbacks"], frame["slots"])
        self.assertEqual(result["frames"][0]["groups"][0]["first"][0], 0)
        self.assertIn(0, [o for g in result["joint"] for o in g["first"]])  # published ordinal 0


if __name__ == "__main__":
    unittest.main()
