#!/usr/bin/env python3
"""Synthetic-only tests for forward.py.

Author: Muse Spark (Muse Code, T3 Code)

Every fixture is built in a unique TemporaryDirectory: no real engine log,
no real dump and no frozen evidence file is ever read. The coordinator runs
the real logs; these tests only prove the validator rejects the forged and
split-row failure modes and accepts well-formed synthetic streams in both
profiles (default all-rows and --vertex-only).
"""

import json
import os
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory

import forward

SETTINGS = ["1"] + ["3f800000"] * 9
SKY = "3f800000"
SLOTS = {"6": "0" * 16, "7": "1" * 16, "8": "2" * 16, "9": "3" * 16}
PREFIX = "[12.12.12 12:12:12.123] [42] "

VIEWS = (
    {"dev": 7, "play": 80, "view": "main", "underground": 0,
     "draws": [(0, 1), (1, 2), (2, 1)], "water": [1]},
    {"dev": 8, "play": 81, "view": "pip", "underground": 1,
     "draws": [(0, 1), (1, 1)], "water": []},
    {"dev": 9, "play": 82, "view": "main", "underground": 0,
     "draws": [], "water": []},
)


# One forward draw row with the fixture's fixed field values.
def _row(ordinal, kind, lod=0):
    return {
        "ordinal": ordinal, "kind": kind, "visual": 10 + ordinal,
        "material": 20, "vb": 30, "ib": 40, "stride": 32,
        "baseVertex": 0, "vertexCount": 6, "firstIndex": 0,
        "indexCount": 6, "image": 50, "uvOffset": 0, "lod": lod,
    }


# Formats one LEVELFORWARDDRAW log line from a view and row.
def _draw_line(view, row):
    return ("LEVELFORWARDDRAW %(dev)d %(play)d %(view)s %(ordinal)d %(kind)d "
            "%(visual)d %(material)d %(vb)d %(ib)d %(stride)d %(baseVertex)d "
            "%(vertexCount)d %(firstIndex)d %(indexCount)d %(image)d "
            "%(uvOffset)d %(lod)d" % {"dev": view["dev"], "play": view["play"],
                                      "view": view["view"], **row})


# The LEVELFORWARD header, draw lines and LEVELWATER line of a view.
def _view_lines(view, rows, sky=True):
    lines = [PREFIX + "LEVELFORWARD %d %d %s %d %s" % (
        view["dev"], view["play"], view["view"], len(rows),
        " ".join(SETTINGS))]
    lines += [_draw_line(view, row) for row in rows]
    lines.append("LEVELWATER %d %d %s %d %d" % (
        view["dev"], view["play"], view["view"], view["underground"],
        len(view["water"])))
    for ordinal in view["water"]:
        lines.append("LEVELWATERDRAW %d %d %s %d %s %s %s %s" % (
            view["dev"], view["play"], view["view"], ordinal,
            SLOTS["6"], SLOTS["7"], SLOTS["8"], SLOTS["9"]))
    if sky:
        lines.append("LEVELWATERSKY %d %d %s %s" % (
            view["dev"], view["play"], view["view"], SKY))
    return lines


# SHA-256 hashes of all rows, vertex rows and water rows of a view.
def _hashes(rows):
    kinds = {1: [r for r in rows if r["kind"] == 1],
             2: [r for r in rows if r["kind"] == 2]}
    return {
        "allRowsSHA256": forward._sha_rows(rows),
        "vertexRowsSHA256": forward._sha_rows(kinds[1]),
        "waterRowsSHA256": forward._sha_rows(kinds[2]),
    }


class Fixture:
    """One synthetic world: pins, log lines, dump receipts."""

    # Builds the fixture's rows per view (first draw carries lod0).
    def __init__(self, root, views=VIEWS, sky=True, lod0=0):
        self.root = Path(root)
        self.views = views
        self.all_rows = {}
        for view in views:
            rows = [_row(ordinal, kind, lod=lod0 if ordinal == 0 else 0)
                    for ordinal, kind in view["draws"]]
            self.all_rows[(view["dev"], view["play"], view["view"])] = rows
        self.log_path = self.root / "engine.log"
        self.pins_path = self.root / "forward-pins.json"
        self.water_path = self.root / "water-pins.json"
        self.dump = self.root / "dump"
        self.out_path = self.root / "report.json"
        self._write(sky=sky)

    # The (dev, play, view) key of a fixture view.
    def key(self, view):
        return (view["dev"], view["play"], view["view"])

    # Writes log, pins and dump receipts for every view.
    def _write(self, sky=True):
        forward_inputs = []
        water_views = []
        for view in self.views:
            rows = self.all_rows[self.key(view)]
            hashes = _hashes(rows)
            forward_inputs.append({
                "dev": view["dev"], "play": view["play"], "view": view["view"],
                "settings": list(SETTINGS), "inputs": len(rows),
                "vertex": sum(1 for r in rows if r["kind"] == 1),
                "issued": 0, **hashes,
            })
            water_views.append({
                "dev": view["dev"], "play": view["play"], "view": view["view"],
                "underground": view["underground"],
                "water": list(view["water"]),
            })
        self.pins_path.write_text(json.dumps({
            "fields": list(forward.FIELDS), "settings": "s", "record": "r",
            "inputs": forward_inputs,
        }), encoding="utf-8")
        self.water_path.write_text(json.dumps({
            "algorithm": "FNV-1a 64", "ordinal": "zero-based",
            "generation": 1, "views": water_views, "slotHashes": dict(SLOTS),
        }), encoding="utf-8")
        lines = []
        for view in self.views:
            lines += _view_lines(view, self.all_rows[self.key(view)], sky=sky)
        lines.insert(0, "unrelated engine banner line")
        self.log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        for view in self.views:
            folder = self.dump / ("f%d" % view["play"])
            folder.mkdir(parents=True, exist_ok=True)
            rows = self.all_rows[self.key(view)]
            (folder / (view["view"] + ".forward")).write_bytes(
                b"".join(forward.pack_row(r) for r in rows))

    # CLI arguments for one run, optionally --vertex-only or another output.
    def args(self, vertex_only=False, output=None):
        argv = ["--log", str(self.log_path), "--pins", str(self.pins_path),
                "--water-pins", str(self.water_path),
                "--dump", str(self.dump),
                "--output", str(self.out_path if output is None else output)]
        if vertex_only:
            argv.append("--vertex-only")
        return argv

    # Runs forward.main and returns (exit code, parsed report).
    def run(self, vertex_only=False, output=None):
        code = forward.main(self.args(vertex_only, output))
        report = json.loads((self.out_path if output is None else
                             Path(output)).read_text(encoding="utf-8"))
        return code, report

    # Failure codes of a report, in order.
    def codes(self, report):
        return [f["code"] for f in report["failures"]]

    # Rewrites vertex-kind receipts in the dump from the current rows.
    def rewrite_vertex_receipts(self):
        for view in self.views:
            folder = self.dump / ("f%d" % view["play"])
            rows = [r for r in self.all_rows[self.key(view)]
                    if r["kind"] == 1]
            (folder / (view["view"] + ".forward")).write_bytes(
                b"".join(forward.pack_row(r) for r in rows))


# Forward draw log/receipt validation tests.
class ForwardTest(unittest.TestCase):
    # The default fixture validates (exit 0, no failures).
    def test_default_positive(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            code, report = fix.run()
            self.assertEqual(code, 0)
            self.assertEqual(report["status"], "valid")
            self.assertEqual(report["failure_count"], 0)
            self.assertEqual(report["totals"]["inputs"] if "inputs" in
                            report["totals"] else report["totals"]["draw_rows"],
                            5)
            by_view = {(v["dev"], v["play"], v["view"]): v
                       for v in report["views"]}
            self.assertEqual(by_view[(7, 80, "main")]["inputs"], 3)
            self.assertEqual(by_view[(9, 82, "main")]["expected_bytes"], 0)

    # Vertex-only mode against rewritten receipts keeps the original
    # ordinals and still validates.
    def test_vertex_only_positive_keeps_original_ordinals(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp, sky=False)
            fix.rewrite_vertex_receipts()
            code, report = fix.run(vertex_only=True)
            self.assertEqual(code, 0)
            self.assertEqual(report["status"], "valid")
            raw = (fix.dump / "f80" / "main.forward").read_bytes()
            # Original ordinals 0 and 2 survive; the kind-2 row is dropped.
            self.assertEqual(len(raw), 2 * forward.ROW_BYTES)
            first = int.from_bytes(raw[0:4], "little")
            second = int.from_bytes(
                raw[forward.ROW_BYTES:forward.ROW_BYTES + 4], "little")
            self.assertEqual((first, second), (0, 2))
            # The empty view still needs an existing, empty receipt.
            self.assertEqual(
                (fix.dump / "f82" / "main.forward").read_bytes(), b"")

    # An extra token on a draw row is rejected.
    def test_draw_row_extra_token_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            text = fix.log_path.read_text(encoding="utf-8")
            line = next(l for l in text.splitlines()
                        if l.endswith(" 0") and "LEVELFORWARDDRAW" in l)
            fix.log_path.write_text(
                text.replace(line, line + " 999", 1), encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_malformed", fix.codes(report))

    # Moving the LEVELFORWARD 8 81 pip header into another block (split
    # block) is rejected.
    def test_split_block_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            lines = fix.log_path.read_text(encoding="utf-8").splitlines()
            stray = next(l for l in lines if "LEVELFORWARD 8 81 pip" in l)
            rest = [l for l in lines if l != stray]
            rest.insert(3, stray)  # next view header inside the first group
            fix.log_path.write_text("\n".join(rest) + "\n", encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            codes = fix.codes(report)
            self.assertIn("view_sequence", codes)
            self.assertIn("view_split", codes)

    # An unknown LEVELWATERXX prefix is handled gracefully (exit 1,
    # no crash).
    def test_unknown_water_prefix_graceful(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            with fix.log_path.open("a", encoding="utf-8") as stream:
                stream.write("LEVELWATERXX 7 80 main 0\n")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_malformed", fix.codes(report))

    # An unknown LEVELFORWARDXX prefix is handled gracefully (exit 1).
    def test_unknown_forward_prefix_graceful(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            with fix.log_path.open("a", encoding="utf-8") as stream:
                stream.write("LEVELFORWARDXX 7 80 main 0\n")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_malformed", fix.codes(report))

    # Foreign LEVELFOO diagnostics, prefixed or not, are ignored.
    def test_foreign_level_diagnostics_ignored(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            lines = fix.log_path.read_text(encoding="utf-8").splitlines()
            foreign = [
                "LEVELFOO 1 2 main",
                PREFIX + "LEVELFOO 1 2 main",
                PREFIX + "LEVELLIFE 7 80 main 0",
                "LEVELLIFE 7 80 main 0",
                "LEVELSUN 7 80 main 0 0 0",
                PREFIX + "LEVELSUN 7 80 main 0 0 0",
                "LEVELIVE 7 80 main 0",
                "LEVELCAT 7 80 main 0",
                "LEVELIVE " + "x" * 5000,
                PREFIX + "LEVELSUN " + "x" * 5000,
                "LEVELFOO " + "x" * 5000,
                "ordinary log noise",
                PREFIX + "ordinary log noise",
            ]
            for offset, line in enumerate(foreign, 1):
                lines.insert(offset, line)
            fix.log_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 0)
            self.assertEqual(report["status"], "valid")
            self.assertEqual(report["failure_count"], 0)

    # A -0 LOD token is rejected (non-canonical).
    def test_minus_zero_lod_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            text = fix.log_path.read_text(encoding="utf-8")
            line = next(l for l in text.splitlines()
                        if "LEVELFORWARDDRAW 7 80 main 0 " in l)
            tokens = line.split()
            tokens[-1] = "-0"
            fix.log_path.write_text(
                text.replace(line, " ".join(tokens), 1), encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_malformed", fix.codes(report))

    # A non-canonical uint (leading zero) on a draw row is rejected.
    def test_noncanonical_uint_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            text = fix.log_path.read_text(encoding="utf-8")
            line = next(l for l in text.splitlines()
                        if "LEVELFORWARDDRAW 7 80 main 0 " in l)
            fix.log_path.write_text(
                text.replace(" 7 80 main 0 ", " 7 80 main 00 ", 1),
                encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_malformed", fix.codes(report))

    # LEVELWATERSKY rows in vertex-only mode fail as sky_unexpected.
    def test_sky_present_in_vertex_only(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)  # log carries LEVELWATERSKY rows
            fix.rewrite_vertex_receipts()
            code, report = fix.run(vertex_only=True)
            self.assertEqual(code, 1)
            self.assertIn("sky_unexpected", fix.codes(report))

    # A non-finite sky value is rejected.
    def test_sky_nonfinite_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            text = fix.log_path.read_text(encoding="utf-8")
            line = next(l for l in text.splitlines()
                        if l.startswith("LEVELWATERSKY"))
            fix.log_path.write_text(
                text.replace(line, line.rsplit(" ", 1)[0] + " 7fc00000", 1),
                encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("sky_nonfinite", fix.codes(report))

    # Deleting f82/main.forward fails as dump_missing.
    def test_empty_receipt_missing(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            (fix.dump / "f82" / "main.forward").unlink()
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("dump_missing", fix.codes(report))

    # Two planted faults (receipt byte flip and a log mutation) are both
    # reported in one run.
    def test_competing_mutations_both_reported(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            # Mutation 1: flip one receipt byte in the first view.
            target = fix.dump / "f80" / "main.forward"
            raw = bytearray(target.read_bytes())
            raw[10] ^= 0xFF
            target.write_bytes(bytes(raw))
            # Mutation 2: wrong underground flag in the second view.
            text = fix.log_path.read_text(encoding="utf-8")
            line = next(l for l in text.splitlines()
                        if l.startswith("LEVELWATER 8 81 pip"))
            fix.log_path.write_text(
                text.replace(line, line.replace("pip 1 0", "pip 0 0", 1), 1),
                encoding="utf-8")
            code, report = fix.run()
            self.assertEqual(code, 1)
            codes = fix.codes(report)
            self.assertIn("dump_mismatch", codes)
            self.assertIn("water_underground", codes)

    # A 5000-digit draw line is handled gracefully (exit 1).
    def test_oversized_line_graceful(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            with fix.log_path.open("a", encoding="utf-8") as stream:
                stream.write("LEVELFORWARDDRAW " + "9" * 5000 + "\n")
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("line_oversize", fix.codes(report))

    # An oversized receipt (MAX_DRAWS rows + 1 byte) is bounded/rejected.
    def test_receipt_oversize_bounded(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            target = fix.dump / "f81" / "pip.forward"
            target.write_bytes(b"\0" * (forward.MAX_DRAWS *
                                        forward.ROW_BYTES + 1))
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("dump_oversize", fix.codes(report))

    # A 7-byte receipt (not a row multiple) is rejected.
    def test_receipt_nonmultiple_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            target = fix.dump / "f81" / "pip.forward"
            target.write_bytes(b"\0" * 7)
            code, report = fix.run()
            self.assertEqual(code, 1)
            self.assertIn("dump_malformed", fix.codes(report))

    # Swapping the first two water-pin views misaligns the profile split
    # and is rejected.
    def test_profile_split_misaligned(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            doc = json.loads(fix.water_path.read_text(encoding="utf-8"))
            doc["views"][0], doc["views"][1] = doc["views"][1], doc["views"][0]
            fix.water_path.write_text(json.dumps(doc), encoding="utf-8")
            code = forward.main(fix.args())
            self.assertEqual(code, 2)
            self.assertFalse(fix.out_path.exists())

    # Malformed pins JSON, a list, and a wrong-fields object are rejected.
    def test_malformed_pins_rejected(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            for bad in ("{not json", "[1, 2]", '{"fields": []}'):
                fix.pins_path.write_text(bad, encoding="utf-8")
                if fix.out_path.exists():
                    fix.out_path.unlink()
                code = forward.main(fix.args())
                self.assertEqual(code, 2, bad)
                self.assertFalse(fix.out_path.exists())
            fix.pins_path.write_text('{"a": NaN}', encoding="utf-8")
            code = forward.main(fix.args())
            self.assertEqual(code, 2)
            self.assertFalse(fix.out_path.exists())

    # --output aliasing the log, pins, water pins or dump exits 2.
    def test_output_alias_log_pins_dump(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            for alias in (fix.log_path, fix.pins_path, fix.water_path,
                          fix.dump, fix.dump / "f80"):
                code = forward.main(fix.args(output=alias))
                self.assertEqual(code, 2, str(alias))

    # The output-alias guard fires even when the receipt file is missing.
    def test_output_alias_missing_receipt(self):
        # The guard fires even when the expected receipt does not exist.
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            missing = fix.dump / "f80" / "main.forward"
            missing.unlink()
            code = forward.main(fix.args(output=missing))
            self.assertEqual(code, 2)
            self.assertFalse(missing.exists())

    # --output aliasing an existing receipt exits 2.
    def test_output_alias_existing_receipt(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            receipt = fix.dump / "f80" / "main.forward"
            code = forward.main(fix.args(output=receipt))
            self.assertEqual(code, 2)

    # --output as a hardlink to the log exits 2.
    def test_output_alias_hardlink(self):
        with TemporaryDirectory() as tmp:
            fix = Fixture(tmp)
            link = fix.root / "log-link.log"
            try:
                os.link(fix.log_path, link)
            except OSError as error:
                self.skipTest("hardlinks unavailable: %s" % error)
            code = forward.main(fix.args(output=link))
            self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
