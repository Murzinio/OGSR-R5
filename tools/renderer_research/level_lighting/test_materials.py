#!/usr/bin/env python3
"""Synthetic CPU-only tests for materials.py.

Author: Muse Code (Muse Spark, T3 Code)

Every fixture is generated in memory and written to a temporary directory; the
repository holds no sample logs or dumps. The log rows follow the frozen
LEVELIVE grammar and the LEVELGBMAT chunking the checker enforces, the issued
receipts follow the dense decimal ten-word layout, and the position alpha
halves are brute-forced so their float32 bits carry exactly the FXC nibble of
the logged factor. Each negative case breaks exactly one rule.

Run with:
  py -3.11 -B -m unittest discover -s tools/renderer_research/level_lighting -p "test_materials.py"
"""
from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import materials  # noqa: E402

W, H = 8, 4
PIX = W * H
FRAMES = [1, 2]
PIP = [2]
EMPTY16 = "0" * 16
VP16 = " ".join(["00000000"] * 16)
PREFIX = "[14.12.26 00:00:00.000] [1234] "


# Writes log text as UTF-8 bytes.
def write_log(path, text):
    Path(path).write_bytes(text.encode("utf-8"))


# Reads log bytes back as text.
def read_log(path):
    return Path(path).read_bytes().decode("utf-8")


# Float value as its 8-hex float32 bit pattern.
def mhex(value):
    return f"{struct.unpack('<I', struct.pack('<f', float(value)))[0]:08x}"


# Float value of 16 FP16 bits.
def half_to_float(bits):
    return struct.unpack("<e", struct.pack("<H", bits))[0]


_HALF_CACHE = {}


def half_for_q(q):
    """One half pattern whose float32 bits carry nibble q. Positive for q < 16."""
    if q in _HALF_CACHE:
        return _HALF_CACHE[q]
    sign = 0x8000 if q >= 16 else 0
    for half in range(sign, sign + 0x7C00):
        bits = struct.unpack("<I", struct.pack("<f", half_to_float(half)))[0]
        if ((bits >> 21) & 15) + ((bits >> 31) << 4) == q:
            _HALF_CACHE[q] = half
            return half
    raise AssertionError(f"no half encodes nibble {q}")


# R4 material factor quantization: float32 value times 23.25, low 5 bits.
def factor_q(value):
    m32 = np.float32(value)
    return int(m32 * np.float32(23.25)) & 31


# Issued rows as ASCII text, one row per line.
def issued_bytes(rows):
    return "".join(" ".join(str(v) for v in row) + "\n" for row in rows).encode("ascii")


# Writes issued rows to path.
def write_issued(path, rows):
    Path(path).write_bytes(issued_bytes(rows))


# Dense issued rows for the visuals (ordinal, visual, 100+ordinal, ...).
def issued_rows(visuals):
    rows = []
    for ordinal, visual in enumerate(visuals):
        rows.append((ordinal, visual, 100 + ordinal, 0, 1, 32, 0, 3, 3 * ordinal, 3))
    return rows


# One LEVELLIVE view block, with optional LEVELLIGHT and LEVELGBMAT
# word chunks of 16.
def view_block(dev, play, view, draws, digest, words, light=True, gbmat=True):
    lines = [f"LEVELIVE view {dev} {play} {view} 15 7 {W} {H} {draws} {digest} {VP16}"]
    if light:
        lines.append(f"LEVELLIGHT {dev} {view} 0 0 0 {EMPTY16}")
    if gbmat:
        for off in range(0, len(words), 16):
            chunk = words[off:off + 16]
            lines.append(f"LEVELGBMAT {dev} {view} {off} "
                         + " ".join(mhex(w) for w in chunk))
    return lines


# Full log text: every block's lines with the log prefix and CRLF.
def render_log(blocks, extra=()):
    lines = list(extra)
    for block in blocks:
        lines.extend(block)
    return "".join(PREFIX + line + "\r\n" for line in lines)


# Static id raw bytes: 0 first, high_id second, pattern after that.
def id_bytes(visuals, static="cycle", high_id=0x90000001):
    ids = []
    for i in range(PIX):
        if i == 0:
            ids.append(0)
        elif i == 1:
            ids.append(high_id)
        elif static == "none":
            ids.append(0)
        else:
            ids.append(visuals[(i - 2) % len(visuals)] + 1)
    return struct.pack(f"<{PIX}I", *ids)


# Position raw bytes with the per-visual factor LUT in the halves.
def position_bytes(visuals, words, mutate_pixel=None, mutate_half=0x3C00):
    lut = {visual: factor_q(words[i % len(words)]) for i, visual in enumerate(visuals)}
    halves = []
    for i in range(PIX):
        if i in (0, 1):
            halves.append(0x0000)
            continue
        visual = visuals[(i - 2) % len(visuals)]
        halves.append(half_for_q(lut[visual]))
    if mutate_pixel is not None:
        halves[mutate_pixel] = mutate_half
    out = bytearray()
    for half in halves:
        out += struct.pack("<HHHH", 0, 0, 0, half)
    return bytes(out)


class Fixture:
    """One valid log+dump pair: play 1 main, play 2 pip+main, three draws."""

    # Builds a complete materials fixture (log, dump, report) in root;
    # mutate/static select the planted variant.
    def __init__(self, root, visuals=(3, 5, 9), words=(0.5, 1.0, 0.0),
                 mutate=None, static="cycle"):
        self.root = Path(root)
        self.visuals = list(visuals)
        self.words = list(words)
        self.rows = issued_rows(self.visuals)
        self.digest = materials.fnv1a64_words(self.rows)
        self.log = self.root / "run.log"
        self.dump = self.root / "dump"
        self.blocks = [
            view_block(30, 1, "main", len(self.rows), self.digest, self.words),
            view_block(31, 2, "pip", len(self.rows), self.digest, self.words),
            view_block(31, 2, "main", len(self.rows), self.digest, self.words),
        ]
        write_log(self.log, render_log(self.blocks))
        for play in FRAMES:
            folder = self.dump / f"f{play}"
            folder.mkdir(parents=True)
            for view in (["main"] if play == 1 else ["pip", "main"]):
                write_issued(folder / f"{view}.issued", self.rows)
                (folder / f"{view}.id.raw").write_bytes(id_bytes(self.visuals,
                                                                 static=static))
                (folder / f"{view}.position.raw").write_bytes(
                    position_bytes(self.visuals, self.words, **(mutate or {})))
        self.report = materials.analyze(str(self.log), str(self.dump), list(FRAMES),
                                        list(PIP), W, H)

    # Failure codes of the fixture's report, in order.
    def codes(self):
        return [failure["code"] for failure in self.report["failures"]]


# Materials log/dump validation tests.
class MaterialsTest(unittest.TestCase):
    # The default pair validates with three ok samples.
    def test_valid_pair_passes(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            self.assertEqual(fix.report["status"], "valid", fix.report["failures"])
            self.assertEqual(len(fix.report["samples"]), 3)
            for sample in fix.report["samples"]:
                self.assertTrue(sample["ok"])
                self.assertEqual(sample["wrong"], 0)
                self.assertGreater(sample["static_pixels"], 0)
            self.assertEqual(fix.report["parity_claimed"], False)

    # Twenty draws in two GBMAT chunks still validate.
    def test_valid_twenty_draws_two_chunks(self):
        with tempfile.TemporaryDirectory() as root:
            visuals = list(range(20))
            words = [0.5, 1.0] * 10
            fix = Fixture(root, visuals=visuals, words=words)
            self.assertEqual(fix.report["status"], "valid", fix.report["failures"])
            self.assertEqual(fix.report["samples"][0]["draws"], 20)

    # CLI writes the report file and exits 0 on the valid pair.
    def test_cli_exit_zero_and_output_file(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            out = Path(root) / "report.json"
            code = materials.main(["--log", str(fix.log), "--dump", str(fix.dump),
                                   "--frames", "1,2", "--pip", "2",
                                   "--size", f"{W}x{H}", "--output", str(out)])
            self.assertEqual(code, 0)
            import json
            self.assertEqual(json.loads(out.read_text())["status"], "valid")

    # Bad --frames/--pip values exit 2 without validating.
    def test_cli_bad_args_exit_two(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            base = ["--log", str(fix.log), "--dump", str(fix.dump),
                    "--size", f"{W}x{H}"]
            self.assertEqual(materials.main(base + ["--frames", "a"]), 2)
            self.assertEqual(materials.main(base + ["--frames", "1,2", "--pip", "3"]), 2)
            self.assertEqual(materials.main(base + ["--frames", "1,1"]), 2)

    # A mutated material pixel makes the CLI exit 1.
    def test_cli_invalid_exit_one(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, mutate={"mutate_pixel": 5})
            code = materials.main(["--log", str(fix.log), "--dump", str(fix.dump),
                                   "--frames", "1,2", "--pip", "2",
                                   "--size", f"{W}x{H}"])
            self.assertEqual(code, 1)

    # Removing the LEVELGBMAT 30 main lines is rejected.
    def test_missing_gbmat_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            lines = read_log(fix.log).split("\r\n")
            lines = [line for line in lines if "LEVELGBMAT 30 main" not in line]
            write_log(fix.log, "\r\n".join(lines))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("data_missing", [f["code"] for f in rep["failures"]])

    # A GBMAT block for an unsampled play (40/9) is rejected.
    def test_gbmat_on_unsampled_play_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            rows = issued_rows([1])
            digest = materials.fnv1a64_words(rows)
            extra = (f"LEVELIVE view 40 9 main 15 7 {W} {H} 1 {digest} {VP16}",
                     "LEVELLIGHT 40 main 0 0 0 " + EMPTY16,
                     f"LEVELGBMAT 40 main 0 {mhex(0.5)}")
            write_log(fix.log, read_log(fix.log) + render_log([list(extra)]))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("data_unexpected", [f["code"] for f in rep["failures"]])

    # GBMAT words before the LEVELLIGHT line are rejected (order matters).
    def test_gbmat_before_light_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            head = render_log([fix.blocks[0][:1]])
            tail = render_log([fix.blocks[0][1:]] + fix.blocks[1:])
            gbmat = [line for line in fix.blocks[0][2:]]
            write_log(fix.log, head + render_log([gbmat]) + tail)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("data_before_summary", [f["code"] for f in rep["failures"]])

    # Removing the LEVELLIGHT 30 main line is rejected.
    def test_light_missing_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            lines = [line for line in read_log(fix.log).split("\r\n")
                     if "LEVELLIGHT 30 main" not in line]
            write_log(fix.log, "\r\n".join(lines))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            codes = [f["code"] for f in rep["failures"]]
            self.assertTrue("data_before_summary" in codes or "light_missing" in codes)

    # Changing a GBMAT chunk offset 16 to 15 is rejected.
    def test_bad_offset_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            visuals = list(range(20))
            fix = Fixture(root, visuals=visuals, words=[0.5, 1.0] * 10)
            text = read_log(fix.log).replace("LEVELGBMAT 30 main 16 ", "LEVELGBMAT 30 main 15 ")
            write_log(fix.log, text)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("data_offset", [f["code"] for f in rep["failures"]])

    # A short GBMAT chunk that is not the last chunk is rejected.
    def test_short_not_last_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            visuals = list(range(20))
            words = [0.5, 1.0] * 10
            fix = Fixture(root, visuals=visuals, words=words)
            first = f"LEVELGBMAT 30 main 0 " + " ".join(mhex(w) for w in words[:4])
            rest = " ".join(mhex(w) for w in words[4:])
            text = read_log(fix.log)
            start = text.index(PREFIX + "LEVELGBMAT 30 main 0 ")
            end = text.index("\r\n", text.index("LEVELGBMAT 30 main 16 "))
            patched = (text[:start] + PREFIX + first + "\r\n" + PREFIX
                       + f"LEVELGBMAT 30 main 4 {rest}" + text[end:])
            write_log(fix.log, patched)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("data_short_not_last", [f["code"] for f in rep["failures"]])

    # An uppercase hex material word is rejected (canonical lowercase).
    def test_uppercase_word_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            text = read_log(fix.log).replace(mhex(0.5), mhex(0.5).upper(), 1)
            self.assertNotEqual(text, read_log(fix.log))
            write_log(fix.log, text)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            codes = [f["code"] for f in rep["failures"]]
            self.assertTrue("line_malformed" in codes or "data_count_mismatch" in codes)

    # Two material words for three draws fail as data_count_mismatch.
    def test_count_mismatch_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, words=(0.5, 1.0))
            self.assertIn("data_count_mismatch", fix.codes())

    # Rewriting issued row 0 breaks the row digest check.
    def test_digest_mismatch_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            rows = [list(row) for row in fix.rows]
            rows[0] = (0, 3, 999, 0, 1, 32, 0, 3, 0, 3)
            write_issued(fix.dump / "f1" / "main.issued", rows)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("digest_recompute_mismatch",
                          [f["code"] for f in rep["failures"]])

    # Issued rows shortened to two break the receipt count/digest.
    def test_receipt_count_mismatch_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            short = fix.rows[:2]
            digest = materials.fnv1a64_words(short)
            text = read_log(fix.log).replace(fix.digest, digest)
            write_log(fix.log, text)
            write_issued(fix.dump / "f1" / "main.issued", short)
            write_issued(fix.dump / "f2" / "main.issued", short)
            write_issued(fix.dump / "f2" / "pip.issued", short)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("receipt_count_mismatch",
                          [f["code"] for f in rep["failures"]])

    # A static id pointing past the issued rows (999) is unresolved.
    def test_unresolved_static_id_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            raw = bytearray((fix.dump / "f1" / "main.id.raw").read_bytes())
            struct.pack_into("<I", raw, 8, 998 + 1)
            (fix.dump / "f1" / "main.id.raw").write_bytes(bytes(raw))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("unresolved_static_id",
                          [f["code"] for f in rep["failures"]])

    # Two rows for visual 3 make the visual ambiguous and are rejected.
    def test_ambiguous_visual_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            rows = [list(row) for row in fix.rows]
            rows[1] = (1, 3, 101, 0, 1, 32, 0, 3, 3, 3)
            digest = materials.fnv1a64_words([tuple(row) for row in rows])
            text = read_log(fix.log).replace(fix.digest, digest)
            write_log(fix.log, text)
            for play in FRAMES:
                for view in (["main"] if play == 1 else ["pip", "main"]):
                    write_issued(fix.dump / f"f{play}" / f"{view}.issued", rows)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("ambiguous_visual", [f["code"] for f in rep["failures"]])

    # Mutating pixel 5 fails as corrupt_material.
    def test_corrupt_pixel_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, mutate={"mutate_pixel": 5})
            self.assertIn("corrupt_material", fix.codes())
            self.assertEqual(fix.report["status"], "invalid")

    # Three equal words (0.5) match after rotation: rotated_words_match.
    def test_rotated_words_match_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, words=(0.5, 0.5, 0.5))
            self.assertEqual(fix.report["status"], "invalid")
            self.assertIn("rotated_words_match", fix.codes())

    # All-zero material words fail as all_zero_material.
    def test_all_zero_material_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, words=(0.0, 0.0, 0.0))
            self.assertEqual(fix.report["status"], "invalid")
            self.assertIn("all_zero_material", fix.codes())

    # A NaN factor word (7fc00000) fails as material_nonfinite.
    def test_nonfinite_factor_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            text = read_log(fix.log).replace(mhex(0.5), "7fc00000", 1)
            write_log(fix.log, text)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("material_nonfinite", [f["code"] for f in rep["failures"]])

    # A factor of 2.0 (above the allowed range) is rejected.
    def test_out_of_range_factor_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            text = read_log(fix.log).replace(mhex(1.0), mhex(2.0), 1)
            write_log(fix.log, text)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("material_out_of_range", [f["code"] for f in rep["failures"]])

    # A fixture with no static pixels fails as no_static_pixels.
    def test_no_static_pixels_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root, static="none")
            self.assertEqual(fix.report["status"], "invalid")
            self.assertIn("no_static_pixels", fix.codes())

    # Swapping the first two view blocks breaks the view sequence.
    def test_view_sequence_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            blocks = [fix.blocks[1], fix.blocks[0], fix.blocks[2]]
            write_log(fix.log, render_log(blocks))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            codes = [f["code"] for f in rep["failures"]]
            self.assertTrue("pair_view_sequence" in codes or "view_order" in codes)

    # Truncating main.id.raw by 4 bytes breaks the raw size check.
    def test_raw_size_mismatch_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            raw = (fix.dump / "f1" / "main.id.raw").read_bytes()[:-4]
            (fix.dump / "f1" / "main.id.raw").write_bytes(raw)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("raw_size_mismatch", [f["code"] for f in rep["failures"]])

    # Reporting width W+8 in the view line breaks the size check.
    def test_size_mismatch_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            text = read_log(fix.log).replace(f" 15 7 {W} {H} ", f" 15 7 {W + 8} {H} ")
            write_log(fix.log, text)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("size_mismatch", [f["code"] for f in rep["failures"]])

    # An appended LEVELGBMAT error row fails as marker_error.
    def test_error_row_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            write_log(fix.log, read_log(fix.log) + PREFIX + "LEVELGBMAT error boom\r\n")
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("marker_error", [f["code"] for f in rep["failures"]])

    # An extra f9 frame directory fails as extra_frame.
    def test_extra_frame_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            (fix.dump / "f9").mkdir()
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("extra_frame", [f["code"] for f in rep["failures"]])

    # CRLF line endings in an issued file are rejected (LF only).
    def test_issued_crlf_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            path = fix.dump / "f1" / "main.issued"
            path.write_bytes(path.read_bytes().replace(b"\n", b"\r\n"))
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("issued_malformed", [f["code"] for f in rep["failures"]])

    # An issued row renumbered to ordinal 5 is not dense and is rejected.
    def test_issued_non_dense_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            rows = [list(row) for row in fix.rows]
            rows[1] = (5,) + tuple(rows[1][1:])
            digest = materials.fnv1a64_words([tuple(row) for row in rows])
            text = read_log(fix.log).replace(fix.digest, digest)
            write_log(fix.log, text)
            for play in FRAMES:
                for view in (["main"] if play == 1 else ["pip", "main"]):
                    write_issued(fix.dump / f"f{play}" / f"{view}.issued", rows)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("issued_non_dense_ordinal",
                          [f["code"] for f in rep["failures"]])

    # A symlinked raw file is rejected instead of followed.
    def test_symlink_raw_rejected(self):
        with tempfile.TemporaryDirectory() as root:
            fix = Fixture(root)
            target = fix.dump / "f1" / "main.id.raw"
            data = target.read_bytes()
            target.unlink()
            try:
                target.symlink_to(Path(root) / "real.raw")
            except OSError:
                self.skipTest("symlinks need privilege")
            (Path(root) / "real.raw").write_bytes(data)
            rep = materials.analyze(str(fix.log), str(fix.dump), [1, 2], [2], W, H)
            self.assertIn("symlink_raw", [f["code"] for f in rep["failures"]])


if __name__ == "__main__":
    unittest.main()
