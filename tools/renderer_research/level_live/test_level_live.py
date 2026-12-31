#!/usr/bin/env python3
"""Synthetic positive and negative tests for tools/renderer_research/level_live/level_live.py."""


from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import level_live  # noqa: E402

UINT32_MAX = 0xFFFFFFFF


# Float32 value as its little-endian 8-digit hex bits, for fixture log words.
def f32_to_hex(val: float) -> str:
    return f"{struct.unpack('<I', struct.pack('<f', val))[0]:08x}"


# Matrix as hex words in row-major float32 order.
def mat_to_hex_words(mat: np.ndarray) -> list[str]:
    return [f32_to_hex(float(x)) for x in mat.astype(np.float32).ravel()]


# Synthetic view-projection matrix for a play: identity with play-scaled offsets.
def vp_for(play: int) -> np.ndarray:
    mat = np.eye(4, dtype=np.float32)
    mat[0, 3] = float(play) * 0.5
    mat[1, 3] = float(play) * -0.25
    mat[2, 3] = 1.0 + float(play) * 0.01
    return mat


# Synthetic draw rows: count tuples with cycling materials and strides.
def make_draws(count: int) -> list[tuple[int, ...]]:
    return [
        (i, 100 + i, 10 + (i % 7), 0, 0, 32, 10 * i, 50, 3 * i, 30) for i in range(count)
    ]


# One LEVELIVE view log line for the given draws and VP (digest computed when unset).
def view_line(dev: int, play: int, view: str, sector: int, gen: int, w: int, h: int,
              draws: list[tuple[int, ...]], vp: np.ndarray, digest: str | None = None) -> str:
    if digest is None:
        digest = level_live.fnv1a64_words(draws)
    vp_str = " ".join(mat_to_hex_words(vp))
    return (
        f"LEVELIVE view {dev} {play} {view} {sector} {gen} {w} {h} {len(draws)} {digest} {vp_str}"
    )


# One LEVELIVE present log line with main/pip counts and digests.
def present_line(dev: int, play: int, main: list[tuple[int, ...]] | None,
                 pip: list[tuple[int, ...]] | None, main_digest: str | None = None,
                 pip_digest: str | None = None) -> str:
    md = main_digest if main_digest is not None else (
        level_live.fnv1a64_words(main) if main is not None else "-")
    pd = pip_digest if pip_digest is not None else (
        level_live.fnv1a64_words(pip) if pip is not None else "-")
    mc = len(main) if main is not None else 0
    pc = len(pip) if pip is not None else 0
    return f"LEVELIVE present {dev} {play} {mc} {md} {pc} {pd} import=0"


# Writes one sample's issued receipt plus id/depth/color planes, with corruption options.
def write_sample(dump_root: Path, play: int, view: str, w: int, h: int,
                 draws: list[tuple[int, ...]], corrupt_depth: bool = False,
                 corrupt_pixels: bool = False, fg_depth_one: bool = False,
                 raw_scale: float = 1.0) -> None:
    d = dump_root / f"f{play}"
    d.mkdir(parents=True, exist_ok=True)
    issued = "".join(" ".join(str(v) for v in row) + "\n" for row in draws)
    (d / f"{view}.issued").write_bytes(issued.encode("ascii"))
    id_arr = np.zeros((h, w), dtype="<u4")
    color_arr = np.zeros((h, w), dtype="<u4")
    depth_arr = np.ones((h, w), dtype="<f4")
    if draws:
        id_arr[0, 0] = np.uint32(draws[0][1] + 1)
        color_arr[0, 0] = np.uint32(draws[0][2] | 0xFF000000)
        depth_arr[0, 0] = np.float32(1.0 if fg_depth_one else 0.5)
    if corrupt_depth and draws:
        depth_arr[0, 0] = np.float32(np.nan)
    if corrupt_pixels:
        color_arr[0, 0] = np.uint32(0xFF000001)
    if raw_scale != 1.0:
        (d / f"{view}.id.raw").write_bytes(id_arr.tobytes()[: int(len(id_arr.tobytes()) * raw_scale)])
        (d / f"{view}.color.raw").write_bytes(color_arr.tobytes())
        (d / f"{view}.depth.raw").write_bytes(depth_arr.tobytes())
        return
    (d / f"{view}.id.raw").write_bytes(id_arr.tobytes())
    (d / f"{view}.color.raw").write_bytes(color_arr.tobytes())
    (d / f"{view}.depth.raw").write_bytes(depth_arr.tobytes())


def build_run(root: Path, name: str, plays: range, sampled: tuple[int, ...],
              pip_plays: frozenset[int] = frozenset(), with_present: bool = True,
              w: int = 4, h: int = 4, gen: int = 7, dev0: int = 100) -> tuple[Path, Path]:
    """Build a synthetic run: ALL plays logged, only `sampled` on disk.

    pip_plays get a pip view plus pip sample files; other sampled plays are
    main-only. Returns (log_path, dump_root).
    """
    log_path = root / f"{name}.log"
    dump_root = root / f"{name}_dump"
    dump_root.mkdir(parents=True, exist_ok=True)
    lines: list[str] = []
    dev = dev0
    for play in plays:
        main_draws = make_draws(2 + (play % 2))
        has_pip = play in pip_plays
        pip_draws = make_draws(1) if has_pip else None
        vp_main = vp_for(play)
        vp_pip = vp_for(play + 1000)
        if play in sampled:
            write_sample(dump_root, play, "main", w, h, main_draws)
            if has_pip:
                write_sample(dump_root, play, "pip", w, h, pip_draws or [])
        if has_pip and pip_draws is not None:
            lines.append(view_line(dev, play, "pip", -1, gen, w, h, pip_draws, vp_pip))
        lines.append(view_line(dev, play, "main", 5, gen, w, h, main_draws, vp_main))
        if with_present:
            lines.append(present_line(dev, play, main_draws, pip_draws))
        dev += 1
    log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return log_path, dump_root


def build_realistic_pair(root: Path) -> tuple[Path, Path, Path, Path]:
    """5 plays (0..4), only plays 1 and 3 sampled; play 1 pip+main, play 3
    main-only; the R4 control log has view rows but no LEVELIVE present."""
    plays = range(0, 5)
    sampled = (1, 3)
    pip_plays = frozenset({1})
    log, dump = build_run(root, "native", plays, sampled, pip_plays, with_present=True)
    olog, odump = build_run(root, "control", plays, sampled, pip_plays, with_present=False)
    return log, dump, olog, odump


# Copies a built run as the control side of a pair; returns its log and dump paths.
def build_control_copy(root: Path, native_log: Path, native_dump: Path,
                       name: str = "control") -> tuple[Path, Path]:
    import shutil
    log_path = root / f"{name}.log"
    dump_root = root / f"{name}_dump"
    text = native_log.read_text(encoding="utf-8")
    # R4 control: strip every LEVELIVE present row.
    text = "\n".join(
        l for l in text.splitlines() if not l.startswith("LEVELIVE present")
    ) + "\n"
    log_path.write_text(text, encoding="utf-8")
    if dump_root.exists():
        shutil.rmtree(dump_root)
    shutil.copytree(native_dump, dump_root)
    return log_path, dump_root


# One LEVELISSUE log line from selected/digest/progressive/submitted fields.
def issue_line(dev: int, view: str, selected: int, digest: str, progressive: int,
               prog_digest: str, submitted: int) -> str:
    return (f"LEVELISSUE {dev} {view} {selected} {digest} {progressive} "
            f"{prog_digest} {submitted}")


# One LEVELLOD log line from progressive count and digest.
def lod_line(dev: int, view: str, progressive: int, prog_digest: str) -> str:
    return f"LEVELLOD {dev} {view} {progressive} {prog_digest}"


def view_rows_from_log(log: Path) -> list[tuple[int, str, int, str]]:
    """(dev, view, draws, digest) for every LEVELIVE view row, in log order."""
    rows: list[tuple[int, str, int, str]] = []
    for line in log.read_text(encoding="utf-8").splitlines():
        parts = level_live.strip_log_prefix(line).split()
        if len(parts) >= 11 and parts[0] == "LEVELIVE" and parts[1] == "view":
            rows.append((int(parts[2]), parts[4], int(parts[9]), parts[10]))
    return rows


def append_issues(log: Path, progressive: int = 2, submitted_extra: int = 5) -> None:
    """Append one matching LEVELISSUE row per view row, in the same order."""
    prog_digest = level_live.fnv1a64_words(make_draws(progressive))
    lines = log.read_text(encoding="utf-8").splitlines()
    extra = []
    for dev, view, draws, digest in view_rows_from_log(log):
        extra.append(issue_line(dev, view, draws, digest, progressive, prog_digest,
                                draws + progressive + submitted_extra))
    log.write_text("\n".join(lines + extra) + "\n", encoding="utf-8")


def append_lods(log: Path, progressive: int = 2) -> None:
    """Append one matching LEVELLOD row per view row, in the same order."""
    prog_digest = level_live.fnv1a64_words(make_draws(progressive))
    lines = log.read_text(encoding="utf-8").splitlines()
    extra = [lod_line(dev, view, progressive, prog_digest)
             for dev, view, _, _ in view_rows_from_log(log)]
    log.write_text("\n".join(lines + extra) + "\n", encoding="utf-8")


# LEVELIVE logs and dumps validated end to end, including pair and profile gates.
class LevelLiveTests(unittest.TestCase):
    # Runs level_live.main with the given arguments; returns its exit code.
    def run_cli(self, *argv: str) -> int:
        return level_live.main(list(argv))

    # Runs the CLI with --output and returns (code, parsed report or empty dict).
    def run_cli_json(self, *argv: str) -> tuple[int, dict]:
        argv = list(argv)
        rc = self.run_cli(*argv)
        if "--output" in argv:
            out = Path(argv[argv.index("--output") + 1])
            return rc, json.loads(out.read_text())
        return rc, {}

    # ---- positive ----

    # Hex words decode big-endian: 3f800000 gives 1.0 and the NaN word stays NaN.
    def test_vp_hex8_big_endian_bits(self):
        words = ["3f800000"] + ["00000000"] * 15
        m = level_live.hex_words_to_f32(words)
        self.assertIsNotNone(m)
        self.assertEqual(float(m[0, 0]), 1.0)
        nan_words = ["7fc00000"] + ["00000000"] * 15
        m2 = level_live.hex_words_to_f32(nan_words)
        self.assertTrue(np.isnan(m2[0, 0]))

    # A realistic sparse pair (frames 1 and 3, five main plus one pip view) passes.
    def test_realistic_sparse_pair(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = build_realistic_pair(root)
            out = root / "report.json"
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--other-log", str(olog), "--other-dump", str(odump),
                              "--frames", "1,3", "--last", "4", "--output", str(out))
            self.assertEqual(rc, 0, out.read_text())
            report = json.loads(out.read_text())
            self.assertTrue(report["ok"])
            self.assertEqual(report["frames"], [1, 3])
            # 5 plays logged in each run, all compared in pair mode.
            self.assertEqual(len(report["primary"]["view_rows"]), 6)  # 5 main + 1 pip
            self.assertEqual(len(report["other"]["view_rows"]), 6)
            self.assertEqual(len(report["primary"]["presents"]), 5)
            self.assertEqual(len(report["other"]["presents"]), 0)

    # A single main-only run with samples at plays 0 and 2 passes.
    def test_single_run_main_only_samples(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0, 2))
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "0,2", "--last", "2")
            self.assertEqual(rc, 0)

    # Timestamp-prefixed log lines are accepted.
    def test_prefixed_lines_accepted(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            lines = [
                f"[13.12.2026 10:00:00.123] [thread] {l}" if l.startswith("LEVELIVE") else l
                for l in log.read_text().splitlines()
            ]
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 0)

    # UINT32_MAX edge frames with loading gaps pass.
    def test_uint32max_edges_with_loading_gaps(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            text = log.read_text()
            # Loading-gap UINT32_MAX frames at the edges may skip device numbers.
            lead = (view_line(90, UINT32_MAX, "main", -1, 7, 4, 4, [], vp_for(0)) + "\n"
                    + present_line(90, UINT32_MAX, [], None) + "\n"
                    + view_line(95, UINT32_MAX, "main", -1, 7, 4, 4, [], vp_for(0)) + "\n"
                    + present_line(95, UINT32_MAX, [], None) + "\n")
            trail = (view_line(200, UINT32_MAX, "main", -1, 7, 4, 4, [], vp_for(0)) + "\n"
                     + present_line(200, UINT32_MAX, [], None) + "\n")
            log.write_text(lead + text + trail)
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 0)

    # ---- bug 1: disk samples vs log, present placement, control presents ----

    # An extra sample folder in the dump fails.
    def test_extra_sample_folder_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0, 2))
            (dump / "f1").mkdir()  # not a sampled frame
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0,2")
            self.assertEqual(rc, 1)

    # Pip logged but its sample files missing fails.
    def test_missing_pip_files_when_pip_logged_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,), frozenset({0}))
            for ext in ("id.raw", "color.raw", "depth.raw", "issued"):
                (dump / "f0" / f"pip.{ext}").unlink()
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Pip files written for a main-only sample fail.
    def test_pip_files_on_main_only_sample_fail(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0, 1), frozenset({0}))
            # play 1 is main-only; planting pip files there must fail.
            write_sample(dump, 1, "pip", 4, 4, make_draws(1))
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0,1")
            self.assertEqual(rc, 1)

    # A present line added to the control log fails the pair.
    def test_present_in_control_log_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = build_realistic_pair(root)
            olog, odump = build_control_copy(root, log, dump)
            # R4 control must reject any LEVELIVE present row.
            olog.write_text(olog.read_text() + present_line(100, 0, make_draws(2), None) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--other-log", str(olog), "--other-dump", str(odump),
                              "--frames", "1,3", "--last", "4")
            self.assertEqual(rc, 1)

    # A present line placed before its main view fails.
    def test_present_before_main_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,), frozenset({0}))
            lines = log.read_text().splitlines()
            # frame dev 100: [pip view, main view, present]; move present before main.
            self.assertTrue(lines[1].startswith("LEVELIVE view") and " main " in lines[1])
            lines[1], lines[2] = lines[2], lines[1]
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # A duplicated present line fails.
    def test_duplicate_present_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            lines = log.read_text().splitlines()
            dup = next(l for l in lines if l.startswith("LEVELIVE present 100"))
            lines.insert(lines.index(dup) + 1, dup)
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # ---- bug 2: VP hex8 bit strings ----

    # A NaN VP word (7fc00000) fails with nonfinite_vp.
    def test_vp_nan_7fc00000_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0, 1))
            lines = []
            for line in log.read_text().splitlines():
                if line.startswith("LEVELIVE view") and " main " in line:
                    parts = line.split()
                    parts[11] = "7fc00000"
                    line = " ".join(parts)
                lines.append(line)
            log.write_text("\n".join(lines) + "\n")
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0,1", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("nonfinite_vp" in e for e in report["errors"]))

    # ---- bug 3: chronology, pip match, generation, contiguity ----

    # The same main play issued twice fails.
    def test_duplicate_main_play_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0,))
            lines = log.read_text().splitlines()
            main0 = next(l for l in lines if l.startswith("LEVELIVE view") and " main " in l)
            lines.append(main0)  # same play 0 again at the end
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Main plays out of order fail.
    def test_reordered_main_play_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0, 2))
            lines = log.read_text().splitlines()
            mains = [i for i, l in enumerate(lines)
                     if l.startswith("LEVELIVE view") and " main " in l]
            p1 = lines[mains[1]].split()
            p2 = lines[mains[2]].split()
            p1[3], p2[3] = p2[3], p1[3]  # swap play 1 and 2 -> out of order
            lines[mains[1]] = " ".join(p1)
            lines[mains[2]] = " ".join(p2)
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0,2")
            self.assertEqual(rc, 1)

    # A pip row whose play differs from its main fails.
    def test_pip_play_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,), frozenset({0}))
            lines = log.read_text().splitlines()
            pip = next(l for l in lines if l.startswith("LEVELIVE view") and " pip " in l)
            parts = pip.split()
            parts[3] = str(int(parts[3]) + 1)
            lines[lines.index(pip)] = " ".join(parts)
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Generation zero on the view rows fails.
    def test_zero_generation_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,), gen=0)
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # A dev gap inside the frame span (non-contiguous dev) fails.
    def test_noncontiguous_dev_inside_span_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 4), (0,))
            lines = log.read_text().splitlines()
            # Drop the whole dev-102 frame (play 2); no --last so only the
            # device-contiguity check can fire.
            kept = [l for l in lines if not l.startswith("LEVELIVE view 102") and not l.startswith("LEVELIVE present 102")]
            log.write_text("\n".join(kept) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # With --last, a gap in the main plays fails (gapless main required).
    def test_gapless_main_required_with_last(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 4), (0, 3))
            lines = log.read_text().splitlines()
            kept = [l for l in lines if not l.startswith("LEVELIVE view 102") and not l.startswith("LEVELIVE present 102")]
            log.write_text("\n".join(kept) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "0,3", "--last", "3")
            self.assertEqual(rc, 1)

    # ---- bug 4: canonical fields, receipt rules, pixel rules ----

    # Non-canonical uint fields (007, 4294967296, +5) each fail.
    def test_noncanonical_uint_field_fails(self):
        for bad in ("007", "4294967296", "+5"):
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump = build_run(root, "native", range(0, 2), (0,))
                lines = log.read_text().splitlines()
                parts = lines[0].split()
                parts[2] = bad  # dev field
                lines[0] = " ".join(parts)
                log.write_text("\n".join(lines) + "\n")
                rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
                self.assertEqual(rc, 1, bad)

    # Bad sector fields (-2, 4294967296, abc) each fail.
    def test_bad_sector_fails(self):
        for bad in ("-2", "4294967296", "abc"):
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump = build_run(root, "native", range(0, 2), (0,))
                lines = log.read_text().splitlines()
                parts = lines[0].split()
                parts[5] = bad
                lines[0] = " ".join(parts)
                log.write_text("\n".join(lines) + "\n")
                rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
                self.assertEqual(rc, 1, bad)

    # A receipt whose ordinals skip a value fails as non-dense.
    def test_non_dense_receipt_ordinal_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            draws = make_draws(2)
            shifted = [(i + 1,) + row[1:] for i, row in enumerate(draws)]
            issued = "".join(" ".join(str(v) for v in row) + "\n" for row in shifted)
            (dump / "f0" / "main.issued").write_bytes(issued.encode("ascii"))
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # A receipt visual past the level's visuals fails with out_of_range_visual.
    def test_out_of_range_visual_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            draws = [(0, UINT32_MAX, 10, 0, 0, 32, 0, 50, 0, 30)]
            # Keep the log consistent: 1 draw, matching digest.
            lines = log.read_text().splitlines()
            main0 = next(i for i, l in enumerate(lines)
                         if l.startswith("LEVELIVE view") and " main " in l)
            parts = lines[main0].split()
            parts[9] = "1"
            parts[10] = level_live.fnv1a64_words(draws)
            lines[main0] = " ".join(parts)
            pres = next(i for i, l in enumerate(lines) if l.startswith("LEVELIVE present 100"))
            pparts = lines[pres].split()
            pparts[4] = "1"
            pparts[5] = parts[10]
            lines[pres] = " ".join(pparts)
            log.write_text("\n".join(lines) + "\n")
            issued = " ".join(str(v) for v in draws[0]) + "\n"
            (dump / "f0" / "main.issued").write_bytes(issued.encode("ascii"))
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("out_of_range_visual" in e for e in report["errors"]))

    # A material id past 24 bits fails with material_over_24_bits.
    def test_material_over_24_bits_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            draws = [(0, 100, 0x1000000, 0, 0, 32, 0, 50, 0, 30)]
            lines = log.read_text().splitlines()
            main0 = next(i for i, l in enumerate(lines)
                         if l.startswith("LEVELIVE view") and " main " in l)
            parts = lines[main0].split()
            parts[9] = "1"
            parts[10] = level_live.fnv1a64_words(draws)
            lines[main0] = " ".join(parts)
            pres = next(i for i, l in enumerate(lines) if l.startswith("LEVELIVE present 100"))
            pparts = lines[pres].split()
            pparts[4] = "1"
            pparts[5] = parts[10]
            lines[pres] = " ".join(pparts)
            log.write_text("\n".join(lines) + "\n")
            issued = " ".join(str(v) for v in draws[0]) + "\n"
            (dump / "f0" / "main.issued").write_bytes(issued.encode("ascii"))
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("material_over_24_bits" in e for e in report["errors"]))

    # Two rows giving one visual conflicting materials fail with conflicting_material.
    def test_conflicting_material_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            draws = make_draws(2)
            # Same visual as row 0 but a different material -> conflict.
            rows = [draws[0], (1, draws[0][1], draws[0][2] + 1, 0, 0, 32, 10, 50, 3, 30)]
            lines = log.read_text().splitlines()
            main0 = next(i for i, l in enumerate(lines)
                         if l.startswith("LEVELIVE view") and " main " in l)
            parts = lines[main0].split()
            parts[9] = "2"
            parts[10] = level_live.fnv1a64_words(rows)
            lines[main0] = " ".join(parts)
            pres = next(i for i, l in enumerate(lines) if l.startswith("LEVELIVE present 100"))
            pparts = lines[pres].split()
            pparts[4] = "2"
            pparts[5] = parts[10]
            lines[pres] = " ".join(pparts)
            log.write_text("\n".join(lines) + "\n")
            issued = "".join(" ".join(str(v) for v in r) + "\n" for r in rows)
            (dump / "f0" / "main.issued").write_bytes(issued.encode("ascii"))
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("conflicting_material" in e for e in report["errors"]))

    # Foreground depth written as exactly 1 fails with fg_depth_one.
    def test_foreground_depth_one_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            write_sample(dump, 0, "main", 4, 4, make_draws(2), fg_depth_one=True)
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("fg_depth_one" in e for e in report["errors"]))

    # ---- bug 5: pair robustness, no KeyError, no large rereads ----

    # A CRLF primary receipt fails the pair, and the JSON report is still written.
    def test_pair_bad_primary_receipt_fails_with_json(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = build_realistic_pair(root)
            # Corrupt the primary receipt (CRLF) -> must fail via JSON report,
            # not raise KeyError in the pair block.
            issued = (dump / "f1" / "main.issued").read_bytes()
            (dump / "f1" / "main.issued").write_bytes(issued.replace(b"\n", b"\r\n"))
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--other-log", str(olog), "--other-dump", str(odump),
                                           "--frames", "1,3", "--last", "4", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertFalse(report["ok"])
            self.assertTrue(any("crlf_in_receipt" in e for e in report["errors"]))

    # A half-scale raw plane fails with raw_size_mismatch, report still written.
    def test_pair_length_invalid_raw_fails_with_json(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = build_realistic_pair(root)
            # Truncate one primary raw so its length is invalid.
            write_sample(dump, 3, "main", 4, 4, make_draws(3), raw_scale=0.5)
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--other-log", str(olog), "--other-dump", str(odump),
                                           "--frames", "1,3", "--last", "4", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("raw_size_mismatch" in e for e in report["errors"]))

    # ---- carried-over regressions ----

    # Swapped main/pip ordering fails.
    def test_swapped_ordering_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,), frozenset({0}))
            lines = log.read_text().splitlines()
            lines[0], lines[1] = lines[1], lines[0]  # main before pip
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # A dropped present line fails.
    def test_dropped_present_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            lines = [l for l in log.read_text().splitlines()
                     if not l.startswith("LEVELIVE present 101")]
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # A view digest replaced by ffffffffffffffff fails.
    def test_mismatched_digest_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            good = level_live.fnv1a64_words(make_draws(2))
            log.write_text(log.read_text().replace(good, "ffffffffffffffff", 1))
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Reusing an earlier play's camera (stale VP) fails.
    def test_stale_camera_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0, 1, 2))
            same = " ".join(mat_to_hex_words(vp_for(0)))
            lines = []
            for line in log.read_text().splitlines():
                if line.startswith("LEVELIVE view") and " main " in line:
                    parts = line.split()
                    parts[11:27] = same.split()
                    line = " ".join(parts)
                lines.append(line)
            log.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0,1,2")
            self.assertEqual(rc, 1)

    # A corrupted depth plane fails.
    def test_invalid_depth_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            write_sample(dump, 0, "main", 4, 4, make_draws(2), corrupt_depth=True)
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Corrupted pixels in the control dump fail the pair comparison.
    def test_wrong_pixels_fail_in_pair(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = build_realistic_pair(root)
            olog, odump = build_control_copy(root, log, dump)
            write_sample(odump, 1, "main", 4, 4, make_draws(3), corrupt_pixels=True)
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--other-log", str(olog), "--other-dump", str(odump),
                              "--frames", "1,3", "--last", "4")
            self.assertEqual(rc, 1)

    # A pair row value changed in the control log fails.
    def test_pair_row_value_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = build_realistic_pair(root)
            olog, odump = build_control_copy(root, log, dump)
            lines = olog.read_text().splitlines()
            # Change a width on an unsampled play row in the control log.
            for i, l in enumerate(lines):
                parts = l.split()
                if l.startswith("LEVELIVE view") and len(parts) > 7 and parts[4] == "main" and parts[3] == "2":
                    parts[7] = "8"
                    lines[i] = " ".join(parts)
                    break
            olog.write_text("\n".join(lines) + "\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--other-log", str(olog), "--other-dump", str(odump),
                              "--frames", "1,3", "--last", "4")
            self.assertEqual(rc, 1)

    # LEVELIVE error, import=1 and an R4 present line each fail their runs.
    def test_levelive_error_import_and_r4present_fail(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            log.write_text(log.read_text() + "LEVELIVE error boom\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

            log2, dump2 = build_run(root, "native2", range(0, 2), (0,))
            log2.write_text(log2.read_text().replace("import=0", "import=1", 1))
            rc = self.run_cli("--log", str(log2), "--dump", str(dump2), "--frames", "0")
            self.assertEqual(rc, 1)

            log3, dump3 = build_run(root, "native3", range(0, 2), (0,))
            log3.write_text(log3.read_text() + "R4PRESENT something\n")
            rc = self.run_cli("--log", str(log3), "--dump", str(dump3), "--frames", "0")
            self.assertEqual(rc, 1)

    # Requesting a sampled play that the log never issued fails.
    def test_sampled_play_missing_from_log_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0, 2))
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0,2,9")
            self.assertEqual(rc, 1)

    # ---- PS7: LEVELISSUE / LEVELLOD streams ----

    # Builds a realistic pair plus LEVELISSUE rows (and LEVELLOD when asked).
    def build_issue_pair(self, root: Path, with_lod: bool = False, progressive: int = 2):
        log, dump, olog, odump = build_realistic_pair(root)
        append_issues(olog, progressive=progressive)
        if with_lod:
            append_lods(olog, progressive=progressive)
            append_lods(log, progressive=progressive)
        return log, dump, olog, odump

    # Runs a pair with the issue/lod flags; returns (code, report).
    def run_pair(self, root, log, dump, olog, odump, *extra):
        out = root / "r.json"
        return self.run_cli_json("--log", str(log), "--dump", str(dump),
                                 "--other-log", str(olog), "--other-dump", str(odump),
                                 "--frames", "1,3", "--last", "4",
                                 "--output", str(out), *extra)

    # A correct issue pair passes with require_issue set and require_lod clear.
    def test_require_issue_positive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 0, report["errors"])
            self.assertTrue(report["ok"])
            self.assertTrue(report["issue_lod"]["require_issue"])
            self.assertFalse(report["issue_lod"]["require_lod"])
            streams = report["issue_lod"]["streams"]
            # 5 main + 1 pip view rows in the control log -> 6 issue rows there.
            self.assertEqual(streams["other"]["main"]["issue_rows"], 5)
            self.assertEqual(streams["other"]["pip"]["issue_rows"], 1)
            self.assertEqual(streams["other"]["main"]["mismatches"], 0)
            self.assertEqual(streams["primary"]["main"]["issue_rows"], 0)
            self.assertEqual(len(report["other"]["issues"]), 6)
            self.assertEqual(len(report["primary"]["issues"]), 0)

    # Removing the LEVELISSUE 101 row fails with levelissue_missing.
    def test_require_issue_missing_row_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            olog.write_text("\n".join(l for l in lines if not l.startswith("LEVELISSUE 101")) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_missing" in e for e in report["errors"]))

    # Appending a duplicate LEVELISSUE row fails with levelissue_extra.
    def test_require_issue_extra_row_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            first = next(l for l in olog.read_text().splitlines() if l.startswith("LEVELISSUE"))
            olog.write_text(olog.read_text() + first + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_extra" in e for e in report["errors"]))

    # Malformed LEVELISSUE rows (few fields, bad view and friends) each fail.
    def test_require_issue_malformed_fails(self):
        bad_lines = [
            "LEVELISSUE 100 main 2",                          # too few fields
            "LEVELISSUE 100 side 2 " + "0" * 16 + " 1 " + "0" * 16 + " 9",  # bad view
            "LEVELISSUE 100 main 007 " + "0" * 16 + " 1 " + "0" * 16 + " 9",  # non-canonical
            "LEVELISSUE 100 main 4294967296 " + "0" * 16 + " 1 " + "0" * 16 + " 9",  # > uint32
            "LEVELISSUE 100 main 2 " + "A" * 16 + " 1 " + "0" * 16 + " 9",  # uppercase digest
        ]
        for bad in bad_lines:
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump, olog, odump = self.build_issue_pair(root)
                olog.write_text(olog.read_text() + bad + "\n")
                rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
                self.assertEqual(rc, 1, bad)
                self.assertTrue(
                    any("malformed_levelissue" in e for e in report["errors"]), bad)

    # A LEVELISSUE row in the native log fails with levelissue_not_allowed_in_native.
    def test_require_issue_wrong_mode_native_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            log.write_text(log.read_text() + issue_line(100, "main", 2, "0" * 16, 1, "0" * 16, 9) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_not_allowed_in_native" in e for e in report["errors"]))

    # An issue selected count changed in the control fails levelissue_selected_mismatch.
    def test_require_issue_selected_count_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[3] = str(int(parts[3]) + 1)  # selected count no longer matches draws
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_selected_mismatch" in e for e in report["errors"]))

    # An issue digest changed in the control fails the selected/digest match.
    def test_require_issue_digest_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[4] = "ffffffffffffffff"
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_selected_mismatch" in e for e in report["errors"]))

    # Issue rows reordered in the control fail with levelissue_order_mismatch.
    def test_require_issue_order_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = [i for i, l in enumerate(lines) if l.startswith("LEVELISSUE")]
            lines[idx[0]], lines[idx[1]] = lines[idx[1]], lines[idx[0]]  # swap order
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_order_mismatch" in e for e in report["errors"]))

    # Issue counts summing past submitted fails with levelissue_sum_exceeds_submitted.
    def test_require_issue_sum_exceeds_submitted_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[7] = str(int(parts[3]) + int(parts[5]) - 1)  # selected+progressive > submitted
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_sum_exceeds_submitted" in e for e in report["errors"]))

    # A zero-count issue row passes only with the empty digest; any other digest fails.
    def test_require_issue_zero_count_empty_digest(self):
        # A zero-count row with the empty digest passes; any other digest fails.
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[3], parts[4], parts[5], parts[6], parts[7] = "0", level_live.EMPTY_FNV64, "0", level_live.EMPTY_FNV64, "0"
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            # selected=0 no longer matches the view's draws -> count mismatch, but
            # the zero-count digest itself must be accepted (no zero_count error).
            self.assertEqual(rc, 1)
            self.assertFalse(any("zero_count_digest" in e for e in report["errors"]))

        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[3], parts[4] = "0", "ffffffffffffffff"  # zero count, wrong digest
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_zero_count_digest" in e for e in report["errors"]))

    # UINT32_MAX edge frames with issue rows still match across the pair.
    def test_require_issue_uint32max_edge_frames_matched(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            edge_view = view_line(90, UINT32_MAX, "main", -1, 7, 4, 4, [], vp_for(0))
            edge_pres = present_line(90, UINT32_MAX, [], None)
            log.write_text(edge_view + "\n" + edge_pres + "\n" + log.read_text())
            olog.write_text(edge_view + "\n" + olog.read_text())
            # Rebuild issue rows so the edge view gets a zero-count row too.
            lines = [l for l in olog.read_text().splitlines() if not l.startswith("LEVELISSUE")]
            olog.write_text("\n".join(lines) + "\n")
            append_issues(olog)
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 0, report["errors"])
            # Corrupt the edge row's selected count -> must fail (edge frames match too).
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines)
                       if l.startswith("LEVELISSUE 90 main") )
            parts = lines[idx].split()
            parts[3] = "1"
            parts[7] = "9"
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-issue")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_selected_mismatch" in e for e in report["errors"]))

    # A correct LOD pair passes; require_lod implies require_issue and counts 5 rows.
    def test_require_lod_positive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 0, report["errors"])
            self.assertTrue(report["issue_lod"]["require_lod"])
            self.assertTrue(report["issue_lod"]["require_issue"])  # implied
            streams = report["issue_lod"]["streams"]
            for stream in ("primary", "other"):
                self.assertEqual(streams[stream]["main"]["lod_rows"], 5)
                self.assertEqual(streams[stream]["pip"]["lod_rows"], 1)
                self.assertEqual(streams[stream]["main"]["mismatches"], 0)
                self.assertEqual(len(streams[stream]["main"]["distinct_prog_digests"]), 1)

    # LOD required but absent in the native log fails with levellod_missing:primary.
    def test_require_lod_missing_in_native_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root)
            append_lods(olog)  # LEVELLOD only in the control log
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levellod_missing:primary" in e for e in report["errors"]))

    # An extra LEVELLOD row in the native log fails with levellod_extra.
    def test_require_lod_extra_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            first = next(l for l in log.read_text().splitlines() if l.startswith("LEVELLOD"))
            log.write_text(log.read_text() + first + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levellod_extra" in e for e in report["errors"]))

    # Malformed LEVELLOD rows (few fields, bad view, over-uint32) each fail.
    def test_require_lod_malformed_fails(self):
        for bad in ("LEVELLOD 100 main 2",                       # too few fields
                    "LEVELLOD 100 side 2 " + "0" * 16,           # bad view
                    "LEVELLOD 100 main 4294967296 " + "0" * 16,  # > uint32
                    "LEVELLOD 100 main 2 " + "XYZ"):             # bad digest hex
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
                log.write_text(log.read_text() + bad + "\n")
                rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
                self.assertEqual(rc, 1, bad)
                self.assertTrue(any("malformed_levellod" in e for e in report["errors"]), bad)

    # A LOD progressive count disagreeing with its issue row fails levellod_prog_mismatch_vs_issue.
    def test_require_lod_prog_mismatch_vs_issue_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            # Native LEVELLOD progressive count differs from R4 LEVELISSUE.
            lines = log.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELLOD 100 main"))
            parts = lines[idx].split()
            parts[3] = str(int(parts[3]) + 1)
            parts[4] = level_live.fnv1a64_words(make_draws(int(parts[3])))
            lines[idx] = " ".join(parts)
            log.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levellod_prog_mismatch_vs_issue" in e for e in report["errors"]))

    # A LOD row changed on an active play fails with levellod_pair_mismatch.
    def test_require_lod_pair_mismatch_active_play_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            # Control LEVELLOD differs from native on an active play key.
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines)
                       if l.startswith("LEVELLOD 101 main"))
            parts = lines[idx].split()
            parts[3] = str(int(parts[3]) + 1)
            parts[4] = level_live.fnv1a64_words(make_draws(int(parts[3])))
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levellod_pair_mismatch" in e for e in report["errors"]))

    # Zero progressive passes only with the empty digest; another digest fails.
    def test_require_lod_zero_prog_digest_rule(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True, progressive=0)
            # progressive=0 everywhere -> prog digest must be the empty FNV basis.
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 0, report["errors"])
            lines = log.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELLOD 100 main"))
            parts = lines[idx].split()
            parts[4] = "ffffffffffffffff"
            lines[idx] = " ".join(parts)
            log.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levellod_zero_prog_digest" in e for e in report["errors"]))

    # Requiring LOD without issue rows fails with levelissue_missing (LOD implies issue).
    def test_require_lod_implies_require_issue(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = build_realistic_pair(root)
            append_lods(olog)
            append_lods(log)
            # No LEVELISSUE rows in the control log, but --require-lod implies them.
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_missing" in e for e in report["errors"]))

    # --require-issue without a pair exits 2.
    def test_require_issue_requires_pair_mode(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "0", "--require-issue")
            self.assertEqual(rc, 2)
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "0", "--require-lod")
            self.assertEqual(rc, 2)

    # LEVELISSUE/LEVELLOD error lines fail even without the require flags.
    def test_levelissue_levellod_error_always_fail_without_flags(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            log.write_text(log.read_text() + "LEVELISSUE error boom\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

            log2, dump2 = build_run(root, "native2", range(0, 2), (0,))
            log2.write_text(log2.read_text() + "LEVELLOD error boom\n")
            rc = self.run_cli("--log", str(log2), "--dump", str(dump2), "--frames", "0")
            self.assertEqual(rc, 1)

    # R4DRAW lines added to both logs are not mixed into LEVELIVE and the pair passes.
    def test_r4draw_lines_not_mixed_in(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            log.write_text(log.read_text() + "R4DRAW 100 main 5 " + "0" * 16 + "\n")
            olog.write_text(olog.read_text() + "R4DRAW 100 main 5 " + "0" * 16 + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 0, report["errors"])

    # Timestamp-prefixed issue/LOD lines are accepted.
    def test_require_lod_prefixed_lines_accepted(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            for path in (log, olog):
                lines = []
                for l in path.read_text().splitlines():
                    if l.startswith("LEVELISSUE") or l.startswith("LEVELLOD"):
                        l = f"[13.12.2026 10:00:00.123] [thread] {l}"
                    lines.append(l)
                path.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 0, report["errors"])

    # The issue/LOD report counts 5 issue and 5 LOD rows per stream.
    def test_issue_lod_report_stats(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_issue_pair(root, with_lod=True)
            # Introduce one selected-count mismatch on the control main stream.
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELISSUE 100 main"))
            parts = lines[idx].split()
            parts[3] = str(int(parts[3]) + 1)
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_pair(root, log, dump, olog, odump, "--require-lod")
            self.assertEqual(rc, 1)
            streams = report["issue_lod"]["streams"]
            self.assertEqual(streams["other"]["main"]["issue_rows"], 5)
            self.assertEqual(streams["other"]["main"]["lod_rows"], 5)
            self.assertEqual(streams["other"]["main"]["active_play_rows"], 5)
            self.assertEqual(streams["other"]["main"]["mismatches"], 1)
            self.assertGreater(streams["other"]["main"]["total_selected"], 0)
            self.assertGreater(streams["other"]["main"]["total_progressive"], 0)
            self.assertGreater(streams["other"]["main"]["total_submitted"], 0)
            # make_draws(2 + play%2) -> 2 distinct main digests over plays 0..4.
            self.assertEqual(len(streams["other"]["main"]["distinct_selected_digests"]), 2)
            self.assertEqual(streams["primary"]["main"]["mismatches"], 0)

    # ---- PS7: parse_frames_arg and --last hardening ----

    # parse_frames_arg refuses empty fields, overflow and the reserved UINT32_MAX.
    def test_parse_frames_arg_rejects_empty_fields_and_overflow(self):
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg("1,,2")
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg("")
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg("1,4294967296")
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg("4294967295")  # UINT32_MAX reserved
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg("0,1,0")  # duplicates
        with self.assertRaises(ValueError):
            level_live.parse_frames_arg(",".join(str(i) for i in range(17)))  # max 16
        self.assertEqual(level_live.parse_frames_arg("0,1,2"), [0, 1, 2])

    # A huge --last bound fails fast with non_gapless_main_plays / usage errors.
    def test_last_huge_bound_fails_fast(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0,))
            # Huge --last must fail quickly (bounded missing-play report),
            # not build range(0, 4294967296).
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--last", "4294967295",
                                           "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("non_gapless_main_plays" in e for e in report["errors"]))
            # Out-of-uint32 --last is a CLI error.
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "0", "--last", "4294967296")
            self.assertEqual(rc, 2)


    # ---- N4 M2: --surface mode ----

    SURFACE_KINDS = {1: 0, 2: 1, 3: 2}  # shader id -> kind (1 is Diagnostic)

    # Surface draw rows whose materials are shader ids 1..3 (resolvable via LEVELMAT).
    def surface_draws(self, count: int) -> list[tuple[int, ...]]:
        # Materials are shader ids 1..3 so every receipt resolves via LEVELMAT.
        return [
            (i, 100 + i, (i % 3) + 1, 0, 0, 32, 10 * i, 50, 3 * i, 30)
            for i in range(count)
        ]

    # One LEVELMAT bind log line for a shader/kind/images tuple.
    def mat_line(self, shader: int, kind: int = 1,
                 images: tuple[int, ...] = (0, 1, 2, 3, 4, 5),
                 scale: str = "1", alpha: str = "0") -> str:
        return (f"LEVELMAT bind {shader} {kind} "
                + " ".join(str(i) for i in images) + f" {scale} {alpha}")

    # The LEVELTEX begin/ready/unload lines for a surface sample.
    def surface_tex_lines(self, shaders: int = 4, textures: int = 8,
                          native: int = 1) -> tuple[str, str, str]:
        begin = (f"LEVELTEX begin native={native} shaders={shaders} "
                 f"textures={textures} aniso=4 bias=0")
        ready = f"LEVELTEX ready {textures} 16 4096"
        unload = f"LEVELTEX unload {textures}"
        return begin, ready, unload

    # Writes one surface sample: receipt, id, color and depth planes (with fault options).
    def write_surface_sample(self, dump_root: Path, play: int, view: str,
                             w: int, h: int, draws: list[tuple[int, ...]],
                             bad_alpha: bool = False, bad_diag: bool = False) -> None:
        d = dump_root / f"f{play}"
        d.mkdir(parents=True, exist_ok=True)
        issued = "".join(" ".join(str(v) for v in row) + "\n" for row in draws)
        (d / f"{view}.issued").write_bytes(issued.encode("ascii"))
        id_arr = np.zeros((h, w), dtype="<u4")
        color_arr = np.zeros((h, w), dtype="<u4")
        depth_arr = np.ones((h, w), dtype="<f4")
        if draws:
            id_arr[0, 0] = np.uint32(draws[0][1] + 1)
            kind = self.SURFACE_KINDS.get(draws[0][2], 1)
            rgb = (1, 2, 3) if (kind == 0 and bad_diag) else (
                (255, 0, 255) if kind == 0 else (7, 8, 9))
            alpha = 0 if bad_alpha else 255
            color_arr[0, 0] = np.uint32(rgb[0] | (rgb[1] << 8) | (rgb[2] << 16) | (alpha << 24))
            depth_arr[0, 0] = np.float32(0.5)
        (d / f"{view}.id.raw").write_bytes(id_arr.tobytes())
        (d / f"{view}.color.raw").write_bytes(color_arr.tobytes())
        (d / f"{view}.depth.raw").write_bytes(depth_arr.tobytes())

    def build_surface_pair(self, root: Path, shaders: int = 4, textures: int = 8,
                           with_issue_lod: bool = True,
                           bad_material: int | None = None):
        """Surface pair: LEVELTEX cycle + ordered LEVELMAT binds around the view
        rows, surface pixel semantics in samples, optional issue/lod rows."""
        plays = range(0, 5)
        sampled = (1, 3)
        pip_plays = frozenset({1})
        paths = {}
        for name, with_present in (("native", True), ("control", False)):
            log_path = root / f"{name}.log"
            dump_root = root / f"{name}_dump"
            dump_root.mkdir(parents=True, exist_ok=True)
            begin, ready, unload = self.surface_tex_lines(
                shaders, textures, native=1 if with_present else 0)
            lines = [begin, ready]
            for sid in range(1, shaders):
                kind = self.SURFACE_KINDS[sid]
                lines.append(self.mat_line(
                    sid, kind,
                    images=(6, 1, 2, 3, 4, 5) if kind == 0 else (0, 1, 2, 3, 4, 5),
                    scale="2.5" if kind == 2 else "1",
                    alpha="0.5" if kind == 3 else "0"))
            dev = 100
            for play in plays:
                main_draws = self.surface_draws(2 + (play % 2))
                if bad_material is not None and play == 1:
                    main_draws = [(r[0], r[1], bad_material) + r[3:] for r in main_draws]
                has_pip = play in pip_plays
                pip_draws = self.surface_draws(1) if has_pip else None
                if play in sampled:
                    self.write_surface_sample(dump_root, play, "main", 4, 4, main_draws)
                    if has_pip:
                        self.write_surface_sample(dump_root, play, "pip", 4, 4,
                                                  pip_draws or [])
                if has_pip and pip_draws is not None:
                    lines.append(view_line(dev, play, "pip", -1, 7, 4, 4, pip_draws,
                                           vp_for(play + 1000)))
                lines.append(view_line(dev, play, "main", 5, 7, 4, 4, main_draws,
                                       vp_for(play)))
                if with_present:
                    lines.append(present_line(dev, play, main_draws, pip_draws))
                dev += 1
            lines.append(unload)
            log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            paths[name] = (log_path, dump_root)
        if with_issue_lod:
            append_issues(paths["control"][0])
            append_lods(paths["control"][0])
            append_lods(paths["native"][0])
        return paths["native"] + paths["control"]

    # Runs a surface pair; returns (code, report).
    def run_surface(self, root, log, dump, olog, odump, *extra):
        out = root / "r.json"
        return self.run_cli_json("--log", str(log), "--dump", str(dump),
                                 "--other-log", str(olog), "--other-dump", str(odump),
                                 "--frames", "1,3", "--last", "4",
                                 "--output", str(out), "--surface", *extra)

    # A correct surface pair passes with surface, issue and LOD all required.
    def test_surface_positive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 0, report["errors"])
            self.assertTrue(report["ok"])
            self.assertTrue(report["surface"])
            self.assertTrue(report["require_lod"] and report["require_issue"])
            self.assertEqual(len(report["primary"]["mats"]), 3)
            self.assertEqual(len(report["other"]["mats"]), 3)
            # Per-kind visible pixel counts per sampled view, diagnostic included.
            play1 = next(s for s in report["samples"] if s["play"] == 1)
            counts = play1["views"]["main"]["kind_pixel_counts"]
            self.assertEqual(counts.get("0"), 1)  # first draw uses shader 1 (Diagnostic)

    # --surface without a pair exits 2.
    def test_surface_requires_pair(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = self.build_surface_pair(root)
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "1,3", "--surface")
            self.assertEqual(rc, 2)

    # Surface without its issue/LOD rows fails with levelissue_missing.
    def test_surface_implies_issue_and_lod(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root, with_issue_lod=False)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelissue_missing" in e for e in report["errors"]))

    # Selected plus progressive at most submitted passes; past it fails the sum rule.
    def test_surface_overlap_rule_selected_and_progressive_le_submitted(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            # submitted = max(selected, progressive): sum rule would fail,
            # the surface overlap rule must pass.
            lines = olog.read_text(encoding="utf-8").splitlines()
            extra = []
            for dev, view, draws, digest in view_rows_from_log(olog):
                prog = 2
                prog_digest = level_live.fnv1a64_words(make_draws(prog))
                extra.append(issue_line(dev, view, draws, digest, prog, prog_digest,
                                        max(draws, prog)))
            olog.write_text("\n".join(
                l for l in lines if not l.startswith("LEVELISSUE")) + "\n"
                + "\n".join(extra) + "\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 0, report["errors"])
            # Same rows fail under the default (non-surface) sum rule.
            out = root / "r2.json"
            rc2, report2 = self.run_cli_json(
                "--log", str(log), "--dump", str(dump),
                "--other-log", str(olog), "--other-dump", str(odump),
                "--frames", "1,3", "--last", "4", "--output", str(out),
                "--require-lod")
            self.assertEqual(rc2, 1)
            self.assertTrue(any("levelissue_sum_exceeds_submitted" in e
                                for e in report2["errors"]))

    # Removing one LEVELMAT bind fails with levelmat_count.
    def test_levelmat_missing_bind_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            for p in (log, olog):
                p.write_text("\n".join(
                    l for l in p.read_text().splitlines()
                    if not l.startswith("LEVELMAT bind 2 ")) + "\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_count" in e for e in report["errors"]))

    # LEVELMAT binds out of order fail with levelmat_order_or_id.
    def test_levelmat_order_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            for p in (log, olog):
                lines = p.read_text().splitlines()
                idx = [i for i, l in enumerate(lines) if l.startswith("LEVELMAT bind")]
                lines[idx[0]], lines[idx[1]] = lines[idx[1]], lines[idx[0]]
                p.write_text("\n".join(lines) + "\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_order_or_id" in e for e in report["errors"]))

    # A LEVELMAT kind past its range fails with levelmat_kind_range.
    def test_levelmat_kind_out_of_range_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            for p in (log, olog):
                p.write_text(p.read_text().replace("LEVELMAT bind 2 1 ",
                                                   "LEVELMAT bind 2 4 ", 1))
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_kind_range" in e for e in report["errors"]))

    # A LEVELMAT image past the texture count (8) fails levelmat_image_out_of_range.
    def test_levelmat_image_out_of_range_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root, textures=8)
            for p in (log, olog):
                p.write_text(p.read_text().replace("LEVELMAT bind 1 0 6 1 2 3 4 5",
                                                   "LEVELMAT bind 1 0 8 1 2 3 4 5", 1))
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_image_out_of_range" in e for e in report["errors"]))

    # LEVELMAT scales of 0, -1, nan, inf and abc each fail levelmat_scale_invalid.
    def test_levelmat_scale_must_be_finite_positive(self):
        for bad in ("0", "-1", "nan", "inf", "abc"):
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump, olog, odump = self.build_surface_pair(root)
                for p in (log, olog):
                    lines = p.read_text().splitlines()
                    idx = next(i for i, l in enumerate(lines)
                               if l.startswith("LEVELMAT bind 2 "))
                    parts = lines[idx].split()
                    parts[10] = bad
                    lines[idx] = " ".join(parts)
                    p.write_text("\n".join(lines) + "\n")
                rc, report = self.run_surface(root, log, dump, olog, odump)
                self.assertEqual(rc, 1, bad)
                self.assertTrue(any("levelmat_scale_invalid" in e
                                    for e in report["errors"]), bad)

    # LEVELMAT alpha refs of -0.1, 1.5 and nan each fail levelmat_alpharef_range.
    def test_levelmat_alpharef_in_unit_range(self):
        for bad in ("-0.1", "1.5", "nan"):
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump, olog, odump = self.build_surface_pair(root)
                for p in (log, olog):
                    lines = p.read_text().splitlines()
                    idx = next(i for i, l in enumerate(lines)
                               if l.startswith("LEVELMAT bind 2 "))
                    parts = lines[idx].split()
                    parts[11] = bad
                    lines[idx] = " ".join(parts)
                    p.write_text("\n".join(lines) + "\n")
                rc, report = self.run_surface(root, log, dump, olog, odump)
                self.assertEqual(rc, 1, bad)
                self.assertTrue(any("levelmat_alpharef_range" in e
                                    for e in report["errors"]), bad)

    # A LEVELMAT bind before LEVELTEX ready fails with levelmat_outside_ready_unload.
    def test_levelmat_outside_ready_unload_window_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            for p in (log, olog):
                lines = p.read_text().splitlines()
                bind = next(l for l in lines if l.startswith("LEVELMAT bind 1 "))
                lines.remove(bind)
                ready_idx = next(i for i, l in enumerate(lines)
                                 if l.startswith("LEVELTEX ready"))
                lines.insert(ready_idx, bind)  # bind before ready
                p.write_text("\n".join(lines) + "\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_outside_ready_unload" in e
                                for e in report["errors"]))

    # A LEVELMAT row changed in the control fails with levelmat_pair_mismatch.
    def test_levelmat_pair_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            lines = olog.read_text().splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELMAT bind 3 "))
            parts = lines[idx].split()
            parts[10] = "3.5"  # scale differs from the native log
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_pair_mismatch" in e for e in report["errors"]))

    # LEVELTEX ready 8 against the catalog fails with leveltex_count_mismatch.
    def test_leveltex_ready_count_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            for p in (log, olog):
                p.write_text(p.read_text().replace("LEVELTEX ready 8 ",
                                                   "LEVELTEX ready 7 ", 1))
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltex_count_mismatch" in e for e in report["errors"]))

    # A receipt material of 9 (no LEVELMAT bind) fails receipt_material_unresolved.
    def test_receipt_material_unresolved_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root, bad_material=9)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("receipt_material_unresolved" in e
                                for e in report["errors"]))

    # A non-magenta diagnostic pixel fails with diagnostic_not_magenta.
    def test_diagnostic_pixel_must_be_magenta(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            # play 1 main has 3 draws; first draw material 1 -> Diagnostic.
            self.write_surface_sample(dump, 1, "main", 4, 4, self.surface_draws(3),
                                      bad_diag=True)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("diagnostic_not_magenta" in e for e in report["errors"]))

    # Foreground alpha other than 255 fails with fg_alpha_not_255.
    def test_foreground_alpha_must_be_255(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            self.write_surface_sample(dump, 1, "main", 4, 4, self.surface_draws(3),
                                      bad_alpha=True)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("fg_alpha_not_255" in e for e in report["errors"]))

    # LEVELMAT and LEVELTEX error lines each fail their runs.
    def test_levelmat_and_leveltex_error_lines_fail(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            log.write_text(log.read_text() + "LEVELMAT error boom\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelmat_error_line" in e for e in report["errors"]))
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_surface_pair(root)
            olog.write_text(olog.read_text() + "LEVELTEX error decode_failed\n")
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltex_error_line" in e for e in report["errors"]))


    # ---- N4 M3: --foliage mode ----

    def make_tree_batches(self, n: int, start_ord: int = 0) -> list[list[int]]:
        """Synthetic .trees batches: one instance of 16 finite floats each; the
        first batch is ST (lod=-1 bit pattern), the rest PM windows."""
        batches = []
        for i in range(n):
            inst = [float(i + j) * 0.5 for j in range(16)]
            lod = 0xFFFFFFFF if i == 0 else i
            words = [start_ord + i, lod, 1]
            words += [struct.unpack("<I", struct.pack("<f", v))[0] for v in inst]
            batches.append(words)
        return batches

    # Packs tree batches into their little-endian binary words.
    def trees_bytes(self, batches: list[list[int]]) -> bytes:
        words = [w for b in batches for w in b]
        return struct.pack(f"<{len(words)}I", *words)

    # One LEVELTREE log line computed from the batch bytes.
    def tree_line(self, dev: int, view: str, data: bytes, batches: int,
                  zero: int = 0, tag: str = "LEVELTREE") -> str:
        words = struct.unpack(f"<{len(data) // 4}I", data)
        instances = 0
        i = 0
        while i < len(words):
            instances += words[i + 2]
            i += 3 + words[i + 2] * 16
        return (f"{tag} {dev} {view} {batches} {instances} "
                f"{level_live.trees_digest(data)} {zero}")

    def build_foliage_pair(self, root: Path, batches_per_main: int = 2,
                           with_trees: bool = True):
        """Surface pair plus one ordered LEVELTREE row per view in both logs,
        LEVELTREEISSUE rows in the control, and <view>.trees receipts in the
        sampled views of both dump roots."""
        log, dump, olog, odump = self.build_surface_pair(root)
        for name, lg, dm, issue in (("native", log, dump, False),
                                    ("control", olog, odump, True)):
            lines = lg.read_text(encoding="utf-8").splitlines()
            extra = []
            for dev, view, _, _ in view_rows_from_log(lg):
                n = batches_per_main if view == "main" else 1
                batches = self.make_tree_batches(n)
                data = self.trees_bytes(batches)
                extra.append(self.tree_line(dev, view, data, len(batches)))
                if issue:
                    extra.append(self.tree_line(dev, view, data, len(batches),
                                                tag="LEVELTREEISSUE"))
                if with_trees and dev - 100 in (1, 3):
                    (dm / f"f{dev - 100}" / f"{view}.trees").write_bytes(data)
            lg.write_text("\n".join(lines + extra) + "\n", encoding="utf-8")
        return log, dump, olog, odump

    # Runs a foliage pair; returns (code, report).
    def run_foliage(self, root, log, dump, olog, odump, *extra):
        out = root / "rf.json"
        return self.run_cli_json("--log", str(log), "--dump", str(dump),
                                 "--other-log", str(olog), "--other-dump", str(odump),
                                 "--frames", "1,3", "--last", "4",
                                 "--output", str(out), "--foliage", *extra)

    # A correct foliage pair passes; six tree views are reported.
    def test_foliage_positive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 0, report["errors"])
            self.assertTrue(report["foliage"])
            self.assertTrue(report["surface"])
            self.assertEqual(len(report["primary"]["trees"]), 6)
            self.assertEqual(len(report["other"]["tree_issues"]), 6)
            self.assertEqual(report["foliage_streams"]["primary"]["main"]["total_batches"], 10)
            play1 = next(s for s in report["samples"] if s["play"] == 1)
            trees = play1["views"]["main"]["trees"]
            self.assertEqual(trees["batches"], 2)
            self.assertEqual(trees["st_batches"], 1)  # first batch ST (lod -1)
            self.assertEqual(trees["pm_batches"], 1)
            self.assertEqual(trees["instances"], 2)

    # --foliage without a pair exits 2.
    def test_foliage_requires_pair(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = self.build_foliage_pair(root)
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "1,3", "--foliage")
            self.assertEqual(rc, 2)

    # Removing one LEVELTREE row fails with leveltree_missing.
    def test_foliage_missing_leveltree_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            lines = log.read_text(encoding="utf-8").splitlines()
            victim = next(l for l in lines if l.startswith("LEVELTREE "))
            log.write_text("\n".join(l for l in lines if l != victim) + "\n")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltree_missing" in e for e in report["errors"]))

    # A LEVELTREEISSUE row in the native log fails leveltreeissue_not_allowed_in_native.
    def test_foliage_treeissue_in_native_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            t = next(l for l in log.read_text().splitlines() if l.startswith("LEVELTREE "))
            log.write_text(log.read_text() + t.replace("LEVELTREE ", "LEVELTREEISSUE ") + "\n")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltreeissue_not_allowed_in_native" in e
                                for e in report["errors"]))

    # A tree-issue row changed in the control fails with leveltreeissue_mismatch.
    def test_foliage_treeissue_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            lines = olog.read_text(encoding="utf-8").splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELTREEISSUE "))
            parts = lines[idx].split()
            parts[4] = "999"
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltreeissue_mismatch" in e for e in report["errors"]))

    # A tree row changed on an active play fails with leveltree_pair_mismatch.
    def test_foliage_pair_mismatch_active_play_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            lines = olog.read_text(encoding="utf-8").splitlines()
            idx = next(i for i, l in enumerate(lines)
                       if l.startswith("LEVELTREE ") and l.split()[1] == "101")
            parts = lines[idx].split()
            parts[4] = "77"  # instances differ from the native row for play 1
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltree_pair_mismatch" in e for e in report["errors"]))

    # A missing .trees sample file fails with missing_sample_files.
    def test_foliage_missing_trees_file_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            (dump / "f1" / "main.trees").unlink()
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("missing_sample_files" in e for e in report["errors"]))

    # A .trees file without --foliage fails with extra_sample_files.
    def test_foliage_trees_file_extra_without_flag_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            rc, report = self.run_surface(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("extra_sample_files" in e for e in report["errors"]))

    # One flipped byte in the control .trees fails pair_trees_bytes_mismatch.
    def test_foliage_trees_pair_bytes_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            p = odump / "f1" / "main.trees"
            data = bytearray(p.read_bytes())
            data[-1] ^= 0xFF
            p.write_bytes(bytes(data))
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("pair_trees_bytes_mismatch" in e for e in report["errors"]))

    # Zero batches pass only with the empty digest; a corrupted digest fails.
    def test_foliage_zero_batches_requires_empty_digest(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root, batches_per_main=0)
            # batches=0 rows now carry the empty digest via the builder; corrupt one.
            lines = olog.read_text(encoding="utf-8").splitlines()
            idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELTREE "))
            parts = lines[idx].split()
            parts[5] = "0" * 16
            lines[idx] = " ".join(parts)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltree_zero_batches_digest" in e
                                for e in report["errors"]))

    # LEVELTREE/LEVELTREEISSUE error lines fail even without --foliage.
    def test_leveltree_error_line_fails_without_flag(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 3), (0,))
            log.write_text(log.read_text() + "LEVELTREE error boom\n"
                           + "LEVELTREEISSUE error boom\n")
            out = root / "r.json"
            rc, report = self.run_cli_json("--log", str(log), "--dump", str(dump),
                                           "--frames", "0", "--output", str(out))
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltree_error_line" in e for e in report["errors"]))
            self.assertTrue(any("leveltreeissue_error_line" in e for e in report["errors"]))

    # Malformed tree binaries fail closed; the good two-batch binary parses clean.
    def test_parse_trees_binary_malformed_fails_closed(self):
        good = self.make_tree_batches(2)
        good_bytes = self.trees_bytes(good)

        # Stand-in run object collecting parse errors.
        class FakeRun:
            errors: list[str] = []

        # Parses tree binary data with a fresh stand-in run; returns (batches, errors).
        def parse(data, total=5):
            run = FakeRun()
            run.errors = []
            return level_live.parse_trees_binary(data, total, "t", run), run.errors

        batches, errs = parse(good_bytes)
        self.assertIsNotNone(batches)
        self.assertEqual(errs, [])
        self.assertEqual(len(batches), 2)
        # Truncated batch header (not enough words for ordinal/lod/count).
        _, errs = parse(good_bytes[:-8])
        self.assertTrue(any("trees_truncated" in e for e in errs))
        # Zero instance count.
        bad = list(struct.unpack(f"<{len(good_bytes)//4}I", good_bytes))
        bad[2] = 0
        _, errs = parse(struct.pack(f"<{len(bad)}I", *bad))
        self.assertTrue(any("trees_zero_instance_count" in e for e in errs))
        # Truncated payload (count says 1 instance but floats are missing).
        _, errs = parse(good_bytes[:-4])
        self.assertTrue(any("trees_truncated" in e for e in errs))
        # Size not word aligned.
        _, errs = parse(good_bytes + b"\x01")
        self.assertTrue(any("trees_size_not_word_aligned" in e for e in errs))
        # Non-finite payload float (NaN bits).
        bad = list(struct.unpack(f"<{len(good_bytes)//4}I", good_bytes))
        bad[3] = 0x7FC00000
        _, errs = parse(struct.pack(f"<{len(bad)}I", *bad))
        self.assertTrue(any("trees_nonfinite_payload" in e for e in errs))
        # Ordinals not strictly increasing / out of range of the whole issued.
        bad = list(struct.unpack(f"<{len(good_bytes)//4}I", good_bytes))
        bad[19] = 0  # second batch ordinal repeats 0
        _, errs = parse(struct.pack(f"<{len(bad)}I", *bad))
        self.assertTrue(any("trees_ordinal" in e for e in errs))
        bad = list(struct.unpack(f"<{len(good_bytes)//4}I", good_bytes))
        bad[19] = 5  # >= whole selected draw count 5, out of range
        _, errs = parse(struct.pack(f"<{len(bad)}I", *bad))
        self.assertTrue(any("trees_ordinal" in e for e in errs))
        # Empty file is a valid zero-batch receipt.
        batches, errs = parse(b"")
        self.assertEqual(batches, [])
        self.assertEqual(errs, [])

    def test_parse_trees_binary_ordinal_indexes_whole_issued(self):
        """Tree ordinals index the ENTIRE matching .issued (all selected draws,
        trees interleaved with non-trees), not the tree-only batch list:
        ordinals 1 and 4 among 5 interleaved calls are valid and must stay
        strictly increasing, unique and < the whole draw count."""

        # Tree ordinals index the whole issued set, not only the sampled rows.
        class FakeRun:
            errors: list[str] = []

        # Parses tree binary data with a fresh stand-in run; returns (batches, errors).
        def parse(data, total):
            run = FakeRun()
            run.errors = []
            return level_live.parse_trees_binary(data, total, "t", run), run.errors

        # One tree batch for an ordinal: 16 instance floats from the ordinal.
        def batch(ordinal, lod):
            inst = [float(ordinal + j) * 0.25 for j in range(16)]
            return [ordinal, lod, 1] + [
                struct.unpack("<I", struct.pack("<f", v))[0] for v in inst
            ]

        # Ordinals 1 and 4 among 5 interleaved draws: valid, not dense.
        data = self.trees_bytes([batch(1, 0xFFFFFFFF), batch(4, 1)])
        batches, errs = parse(data, 5)
        self.assertIsNotNone(batches)
        self.assertEqual(errs, [])
        self.assertEqual([b[0] for b in batches], [1, 4])
        # Same bytes are fine with a larger issued, rejected with a smaller one.
        batches, errs = parse(data, 6)
        self.assertIsNotNone(batches)
        self.assertEqual(errs, [])
        _, errs = parse(data, 4)  # ordinal 4 >= whole draw count 4
        self.assertTrue(any("trees_ordinal" in e for e in errs))
        # Out of range: ordinal == whole draw count.
        _, errs = parse(self.trees_bytes([batch(5, 0)]), 5)
        self.assertTrue(any("trees_ordinal" in e for e in errs))
        # Repeated ordinal.
        _, errs = parse(self.trees_bytes([batch(1, 0), batch(1, 1)]), 5)
        self.assertTrue(any("trees_ordinal" in e for e in errs))
        # Unsorted (4 then 1).
        _, errs = parse(self.trees_bytes([batch(4, 0), batch(1, 1)]), 5)
        self.assertTrue(any("trees_ordinal" in e for e in errs))

    # A .trees file truncated by 4 bytes fails with trees_truncated.
    def test_foliage_malformed_trees_file_fails_cli(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            # Truncated payload: grammar broken even though the log row is intact.
            p = dump / "f1" / "main.trees"
            p.write_bytes(p.read_bytes()[:-4])
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("trees_truncated" in e for e in report["errors"]))

    def test_foliage_tree_batches_exceed_selected_unsampled_fails(self):
        """Play 0 (dev 100) is logged but not sampled, so no .trees receipt
        exists for it; its LEVELTREE batches must still not exceed the view's
        selected draws (2 at play 0). Bump the row in both logs and the
        control LEVELTREEISSUE consistently so only this gate fires."""
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_foliage_pair(root)
            for path, tag in ((log, "LEVELTREE"), (olog, "LEVELTREE"),
                              (olog, "LEVELTREEISSUE")):
                lines = path.read_text(encoding="utf-8").splitlines()
                for i, l in enumerate(lines):
                    parts = l.split()
                    if (parts[:1] == [tag] and parts[1] == "100"
                            and parts[2] == "main"):
                        parts[3] = "3"  # > 2 selected draws
                        lines[i] = " ".join(parts)
                path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            rc, report = self.run_foliage(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("leveltree_batches_exceed_selected" in e
                                for e in report["errors"]))

    # ---- N4 M4: --atmosphere mode ----

    ATMOS_ENV = [0.2, 0.3, 0.5, 10.0, 0.5, 0.6, 0.7, 100.0,
                 1.0, 0.9, 0.8, -0.3, -1.0, -0.2, 0.1, 0.12, 0.15]

    # Sky environment words as hex (the default atmosphere env when unset).
    def sky_words(self, env=None) -> list[str]:
        return [f32_to_hex(v) for v in (self.ATMOS_ENV if env is None else env)]

    # One LEVELSKY log line from the given or default sky words.
    def sky_line(self, dev: int, view: str, words=None) -> str:
        return f"LEVELSKY {dev} {view} " + " ".join(
            words if words is not None else self.sky_words())

    def append_skies(self, log: Path, words=None) -> None:
        """Append one ordered LEVELSKY row per view row, in the same order."""
        lines = log.read_text(encoding="utf-8").splitlines()
        extra = [self.sky_line(dev, view, words)
                 for dev, view, _, _ in view_rows_from_log(log)]
        log.write_text("\n".join(lines + extra) + "\n", encoding="utf-8")

    def rewrite_atmosphere_sample(self, dump_root: Path, play: int, view: str,
                                  w: int, h: int, draws: list[tuple[int, ...]],
                                  vp: np.ndarray, sky_shift: int = 0,
                                  bad_bg_alpha: bool = False,
                                  fg_at_grid: bool = False) -> None:
        """Rewrite a 4-file sample with a sky background: every background
        pixel carries the oracle RGBA8 (optionally shifted) with alpha 255;
        one foreground pixel at (1, 1) (or at the (0, 0) grid point when
        fg_at_grid) keeps the surface foreground semantics."""
        d = dump_root / f"f{play}"
        issued = "".join(" ".join(str(v) for v in row) + "\n" for row in draws)
        (d / f"{view}.issued").write_bytes(issued.encode("ascii"))
        vals = level_live.sky_words_to_f32(tuple(self.sky_words()))
        id_arr = np.zeros((h, w), dtype="<u4")
        color_arr = np.zeros((h, w), dtype="<u4")
        depth_arr = np.ones((h, w), dtype="<f4")
        for y in range(h):
            for x in range(w):
                r, g, b, _a, _c = level_live.sky_pixel_rgba(vp, vals, x, y, w, h)
                r = min(255, max(0, r + sky_shift))
                g = min(255, max(0, g + sky_shift))
                b = min(255, max(0, b + sky_shift))
                alpha = 0 if bad_bg_alpha else 255
                color_arr[y, x] = np.uint32(
                    r | (g << 8) | (b << 16) | (alpha << 24))
        if draws:
            fy, fx = (0, 0) if fg_at_grid else (min(1, h - 1), min(1, w - 1))
            id_arr[fy, fx] = np.uint32(draws[0][1] + 1)
            kind = self.SURFACE_KINDS.get(draws[0][2], 1)
            rgb = (255, 0, 255) if kind == 0 else (7, 8, 9)
            color_arr[fy, fx] = np.uint32(
                rgb[0] | (rgb[1] << 8) | (rgb[2] << 16) | (255 << 24))
            depth_arr[fy, fx] = np.float32(0.5)
        (d / f"{view}.id.raw").write_bytes(id_arr.tobytes())
        (d / f"{view}.color.raw").write_bytes(color_arr.tobytes())
        (d / f"{view}.depth.raw").write_bytes(depth_arr.tobytes())

    def build_atmosphere_pair(self, root: Path, sky_shift: int = 0,
                              bad_bg_alpha: bool = False,
                              fg_at_grid: bool = False, with_skies: bool = True):
        """Foliage pair whose sampled views are rewritten with a sky
        background matching the oracle, plus one ordered LEVELSKY row per
        view row in each log."""
        log, dump, olog, odump = self.build_foliage_pair(root)
        for lg, dm in ((log, dump), (olog, odump)):
            if with_skies:
                self.append_skies(lg)
            for dev, view, _, _ in view_rows_from_log(lg):
                play = dev - 100
                if play not in (1, 3):
                    continue
                draws = (self.surface_draws(2 + (play % 2)) if view == "main"
                    else self.surface_draws(1))
                vp = vp_for(play + 1000) if view == "pip" else vp_for(play)
                self.rewrite_atmosphere_sample(
                    dm, play, view, 4, 4, draws, vp,
                    sky_shift=sky_shift, bad_bg_alpha=bad_bg_alpha,
                    fg_at_grid=fg_at_grid)
        return log, dump, olog, odump

    # Runs an atmosphere pair; returns (code, report).
    def run_atmosphere(self, root, log, dump, olog, odump, *extra):
        out = root / "ra.json"
        return self.run_cli_json("--log", str(log), "--dump", str(dump),
                                 "--other-log", str(olog), "--other-dump", str(odump),
                                 "--frames", "1,3", "--last", "4",
                                 "--output", str(out), "--atmosphere", *extra)

    # A correct atmosphere pair passes with all profile gates on.
    def test_atmosphere_positive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 0, report["errors"])
            self.assertTrue(report["atmosphere"])
            self.assertTrue(report["foliage"] and report["surface"])
            self.assertTrue(report["require_lod"] and report["require_issue"])
            self.assertEqual(len(report["primary"]["skies"]), 6)
            self.assertEqual(len(report["other"]["skies"]), 6)
            play1 = next(s for s in report["samples"] if s["play"] == 1)
            oracle = play1["views"]["main"]["sky_oracle"]
            self.assertEqual(oracle["checked"], 1)  # 4x4 grid: only (0, 0) is sky
            self.assertEqual(oracle["max_byte_diff"], 0)

    # --atmosphere without a pair exits 2.
    def test_atmosphere_requires_pair(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, _, _ = self.build_atmosphere_pair(root)
            rc = self.run_cli("--log", str(log), "--dump", str(dump),
                              "--frames", "1,3", "--atmosphere")
            self.assertEqual(rc, 2)

    # A foliage pair with no LEVELSKY rows fails --atmosphere with levelsky_missing.
    def test_atmosphere_implies_foliage_and_gates(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            # Foliage pair without any LEVELSKY rows: --atmosphere must demand them.
            log, dump, olog, odump = self.build_atmosphere_pair(root, with_skies=False)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(report["atmosphere"] and report["foliage"])
            self.assertTrue(any("levelsky_missing" in e for e in report["errors"]))

    # A malformed LEVELSKY row fails with malformed_levelsky.
    def test_atmosphere_malformed_row_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root)
            for p in (log, olog):
                lines = p.read_text().splitlines()
                idx = next(i for i, l in enumerate(lines) if l.startswith("LEVELSKY "))
                parts = lines[idx].split()
                lines[idx] = " ".join(parts[:-1])  # drop one env word
                p.write_text("\n".join(lines) + "\n")
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("malformed_levelsky" in e for e in report["errors"]))

    # A non-finite LEVELSKY word fails with levelsky_nonfinite_words.
    def test_atmosphere_nonfinite_word_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root)
            bad = self.sky_words()
            bad[0] = "7fc00000"  # NaN sky[0]
            for p in (log, olog):
                lines = p.read_text().splitlines()
                for i, l in enumerate(lines):
                    if l.startswith("LEVELSKY "):
                        parts = l.split()
                        lines[i] = " ".join(parts[:3] + bad)
                p.write_text("\n".join(lines) + "\n")
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelsky_nonfinite_words" in e for e in report["errors"]))

    # Invalid sky envs (negative RGB, fogFar not past fogNear and friends) each fail.
    def test_atmosphere_invalid_env_fails(self):
        cases = {
            "negative_sky_rgb": (0, -0.5),
            "fog_far_not_greater_fog_near": (7, 10.0),  # fogFar == fogNear
            "negative_fog_near": (3, -1.0),
        }
        for name, (idx, val) in cases.items():
            with tempfile.TemporaryDirectory() as td:
                root = Path(td)
                log, dump, olog, odump = self.build_atmosphere_pair(root)
                env = list(self.ATMOS_ENV)
                env[idx] = val
                words = self.sky_words(env)
                for p in (log, olog):
                    lines = p.read_text().splitlines()
                    for i, l in enumerate(lines):
                        if l.startswith("LEVELSKY "):
                            parts = l.split()
                            lines[i] = " ".join(parts[:3] + words)
                    p.write_text("\n".join(lines) + "\n")
                rc, report = self.run_atmosphere(root, log, dump, olog, odump)
                self.assertEqual(rc, 1, name)
                self.assertTrue(any(f"levelsky_" in e for e in report["errors"]), name)
        # Zero direction (all three components 0).
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root)
            env = list(self.ATMOS_ENV)
            env[11] = env[12] = env[13] = 0.0
            words = self.sky_words(env)
            for p in (log, olog):
                lines = p.read_text().splitlines()
                for i, l in enumerate(lines):
                    if l.startswith("LEVELSKY "):
                        parts = l.split()
                        lines[i] = " ".join(parts[:3] + words)
                p.write_text("\n".join(lines) + "\n")
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelsky_zero_direction" in e for e in report["errors"]))

    # A LEVELSKY row changed in the control fails with levelsky_pair_mismatch.
    def test_atmosphere_pair_mismatch_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root)
            words = self.sky_words()
            words[0] = f32_to_hex(0.21)  # control env differs in one word
            lines = olog.read_text().splitlines()
            for i, l in enumerate(lines):
                if l.startswith("LEVELSKY "):
                    parts = l.split()
                    lines[i] = " ".join(parts[:3] + words)
            olog.write_text("\n".join(lines) + "\n")
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("levelsky_pair_mismatch" in e for e in report["errors"]))

    # A LEVELSKY error line fails even without --atmosphere.
    def test_levelsky_error_line_fails_without_flag(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump = build_run(root, "native", range(0, 2), (0,))
            log.write_text(log.read_text() + "LEVELSKY error boom\n")
            rc = self.run_cli("--log", str(log), "--dump", str(dump), "--frames", "0")
            self.assertEqual(rc, 1)

    # Background alpha other than 255 in the sky plane fails bg_alpha_not_255.
    def test_atmosphere_bg_alpha_not_255_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root, bad_bg_alpha=True)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("bg_alpha_not_255" in e for e in report["errors"]))

    def test_atmosphere_oracle_rejects_wrong_sky_even_when_pair_agrees(self):
        """Both runs carry the same wrong sky bytes (pair compare passes), but
        the independent oracle must still reject >1 code per channel away
        from the solar rim."""
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root, sky_shift=2)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("sky_oracle_mismatch" in e for e in report["errors"]))
            self.assertFalse(any("pair_raw_bytes_mismatch" in e for e in report["errors"]))

    # Sky bytes off by one pass, with max_byte_diff reported as 1.
    def test_atmosphere_sky_off_by_one_passes(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            log, dump, olog, odump = self.build_atmosphere_pair(root, sky_shift=1)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 0, report["errors"])
            play1 = next(s for s in report["samples"] if s["play"] == 1)
            self.assertEqual(play1["views"]["main"]["sky_oracle"]["max_byte_diff"], 1)

    # No sky coverage on any sampled view fails with no_sky_coverage_across_run.
    def test_atmosphere_no_sky_coverage_fails(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            # Foreground on the only grid point of every sampled view: zero
            # sky pixels checked across the whole run.
            log, dump, olog, odump = self.build_atmosphere_pair(root, fg_at_grid=True)
            rc, report = self.run_atmosphere(root, log, dump, olog, odump)
            self.assertEqual(rc, 1)
            self.assertTrue(any("no_sky_coverage_across_run" in e for e in report["errors"]))


if __name__ == "__main__":
    unittest.main()
