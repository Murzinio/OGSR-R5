#!/usr/bin/env python3
"""Tests for model_cast.py using synthetic TEMP fixtures only.

Author: Muse Spark 1.3 (Meta, T3 Code)

Every fixture is generated under the system temporary directory; nothing is
read from or written to the repository, and no pilot paths appear here. Run
with ``py -3.11 -B``::

    py -3.11 -B -m unittest discover -s tools/renderer_research/level_lighting \
        -p "test_model_cast.py"
"""

import contextlib
import csv
import io
import json
import struct
import tempfile
import unittest
from pathlib import Path

import model_cast

PLAY = 11
DEV = 647
def f2w(value):
    """Float to little-endian u32 word, as the receipts store it."""
    return struct.unpack("<I", struct.pack("<f", value))[0]


LOD_HALF_WORD = f2w(0.5)
LOD_HALF_HEX = "%08x" % LOD_HALF_WORD
IDENTITY_WORDS = ["3f800000" if i % 5 == 0 else "00000000" for i in range(16)]
GENS = {"pip": (1, 2, 3), "main": (4, 5, 6)}
ROW_OK = "100 0 7 x 11 12 0 0 12 - - - - - ok"
ROW_UNK = "- - - - - - 18 0 6 - - - - - unk"


# The slot tail of a dynamic cast row (base, start, count, unk).
def slot_tail(base, start, count):
    return f"- - - - - - {base} {start} {count} - - - - - unk"


# (vb base, index start, index count) of one list position.
def slot_triple(view, casc):
    idx = model_cast.LISTS.index((view, casc))
    return (100 + idx, 500 + 10 * idx, 24)


# LEVELINV cast rows of one list (ok, missing, then instanced rows).
def level_rows(view, casc):
    gen = GENS[view][casc]
    base, start, count = slot_triple(view, casc)
    rows = [f"LEVELINV cast {view} {casc} {gen} 0 ok 0 {ROW_OK}",
            f"LEVELINV cast {view} {casc} {gen} 1 missing 0 "
            f"{slot_tail(base, start, count)}"]
    ordinal = 2
    for _ in range(model_cast.sc.ACCUM_SUFFIX[casc]):
        rows.append(f"LEVELINV cast {view} {casc} {gen} {ordinal} accumulation 0 "
                    f"{ROW_UNK}")
        ordinal += 1
    return rows


# Dynamic visual name; pip cascade 2 uses a name with a space.
def dyn_name(view, casc):
    if (view, casc) == ("pip", 2):
        return "spaced visual name"
    return f"unit_{view}{casc}"


# One dynamic cast pair (DYNINV row plus DYNMAT matrix row).
def dyn_pair(view, casc, ordinal=1, dtype=4, passed=0, count=None, base=None,
             start=None, lod=LOD_HALF_HEX, xfp="00000000", digest="00000000",
             material="unknown", obj=None, name=None, matrix=None):
    if base is None or start is None or count is None:
        triple = slot_triple(view, casc)
        if base is None:
            base = triple[0]
        if start is None:
            start = triple[1]
        if count is None:
            count = triple[2]
    if obj is None:
        obj = 5 + model_cast.LISTS.index((view, casc))
    if name is None:
        name = dyn_name(view, casc)
    words = matrix if matrix is not None else IDENTITY_WORDS
    inv = (f"DYNINV cast {view} {casc} {ordinal} {dtype} {passed} {count} "
           f"{base} {start} {lod} {xfp} {digest} {material} {obj} {name} "
           f"1.5 -2.25 3.0")
    if words == "unknown":
        return [inv, f"DYNMAT cast {view} {casc} {ordinal} unknown"]
    return [inv, f"DYNMAT cast {view} {casc} {ordinal} {' '.join(words)}"]


# The dynamic block lines and pairs for every list.
def dyn_block(dev=DEV, pair_fn=None):
    lines = []
    pairs = []
    for view, casc in model_cast.LISTS:
        made = (pair_fn or dyn_pair)(view, casc)
        if made:
            pairs.extend(made)
    lines.append(f"DYNINV begin cast {dev} {len(pairs) // 2}")
    lines.extend(pairs)
    lines.append(f"DYNINV end cast {dev} {len(pairs) // 2}")
    return "\n".join(lines) + "\n"


# The LEVELINV reference block for every list.
def level_block(dev=DEV, rows_fn=None):
    rows = []
    for view, casc in model_cast.LISTS:
        rows.extend((rows_fn or level_rows)(view, casc))
    lines = [f"LEVELINV begin cast {dev} 100"]
    lines.extend(rows)
    lines.append("LEVELINV shader 3 def_shaders/def_vertex/mtl/synthetic")
    lines.append(f"LEVELINV end cast {dev} {len(rows)}")
    return "\n".join(lines) + "\n"


# Formats one LEVELSUN log line.
def sun_line(view, casc, dev=DEV, play=PLAY, statics=1, batches=0,
             instances=0, dynamic=1, pending=0):
    return (f"LEVELSUN {dev} {play} {view} {casc} {statics} {batches} "
            f"{instances} {dynamic} {pending} {' '.join(IDENTITY_WORDS)}")


# The native sun log, optionally with a decoy row first.
def native_log(play=PLAY, dev=DEV, line_fn=None, decoy=True):
    lines = []
    if decoy:
        lines.append(sun_line("pip", 0, dev=999, play=play + 1))
    for view, casc in model_cast.LISTS:
        lines.append((line_fn or sun_line)(view, casc))
    return "\n".join(lines) + "\n"


# One .models receipt row for a list.
def models_row(view, casc, ordinal=None, dtype=4, obj=None, name=None,
               lod_bits=None, first=None, count=None, vertices=8,
               influences=0, bones=0, mesh_hash=9, alpha_hash=0,
               alpha_bits=0, world=None, wvp=None, palette=None):
    triple = slot_triple(view, casc)
    if ordinal is None:
        ordinal = 1  # statics=1, tree batches=0
    if obj is None:
        obj = 5 + model_cast.LISTS.index((view, casc))
    if name is None:
        name = dyn_name(view, casc)
    model = model_cast._fnv1a64(name.encode("ascii"))
    if lod_bits is None:
        lod_bits = LOD_HALF_WORD
    if first is None:
        first = triple[1]
    if count is None:
        count = triple[2]
    head = [ordinal, dtype, obj, 0, model & 0xFFFFFFFF, model >> 32, lod_bits,
            first, count, vertices, influences, mesh_hash & 0xFFFFFFFF,
            mesh_hash >> 32, alpha_hash & 0xFFFFFFFF, alpha_hash >> 32,
            alpha_bits, bones]
    body = list(world or [0x3F800000 if i % 5 == 0 else 0 for i in range(16)])
    body += list(world or [0x3F800000 if i % 5 == 0 else 0 for i in range(16)])
    body += list(wvp or [0x3F800000 if i % 5 == 0 else 0 for i in range(16)])
    if palette is not None:
        body += list(palette)
    return struct.pack("<%dI" % (65 + len(palette or [])), *(head + body))


# Writes a complete world: reference, dump and native log.
def write_world(root, play=PLAY, dev=DEV, rows_fn=None, pair_fn=None,
                line_fn=None, models_fn=None, drop=(), route_pairs=None,
                ref_prefix="", ref_suffix=""):
    root = Path(root)
    ref = root / "ref.log"
    ref.write_text(ref_prefix + level_block(dev, rows_fn) +
                   dyn_block(dev, pair_fn) + ref_suffix, encoding="utf-8")
    with (root / "route.csv").open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["play_frame", "dev_frame"])
        writer.writerows(route_pairs if route_pairs is not None else [(play, dev)])
    log = root / "native.log"
    log.write_text(native_log(play, dev, line_fn), encoding="utf-8")
    dump = root / "dump"
    play_dir = dump / f"f{play}"
    play_dir.mkdir(parents=True)
    for view, casc in model_cast.LISTS:
        if (view, casc) in drop:
            continue
        made = (models_fn or (lambda v, c: models_row(v, c)))(view, casc)
        if made is None:
            continue
        (play_dir / f"{view}.sun{casc}.models").write_bytes(bytes(made))
    return ref, dump, log


def rich_models(view, casc):
    """Baseline rows: cutout on pip.sun1, skinned on main.sun1."""
    if (view, casc) == ("pip", 1):
        return models_row(view, casc, alpha_hash=9,
                          alpha_bits=model_cast.ALPHAREF_CUTOUT_BITS)
    if (view, casc) == ("main", 1):
        return models_row(view, casc, influences=1, bones=1,
                          palette=[0x3F000000] * 12)
    return models_row(view, casc)


# Positive model-cast tests.
class ModelCastPositiveTests(unittest.TestCase):
    # The baseline world (rich models) validates.
    def test_baseline_valid(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=rich_models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 0)
            self.assertEqual(report["status"], "valid")
            self.assertEqual(report["play"], PLAY)
            self.assertEqual(report["device_frame"], DEV)
            self.assertNotEqual(report["play"], report["device_frame"])
            self.assertEqual(report["reference"]["pairs"], 6)
            self.assertEqual(report["native"]["total_draws"], 6)
            self.assertEqual(report["overlap"]["overall"],
                             {"reference": 6, "native": 6, "identity": 6,
                              "range": 6, "lod": 6, "matrix": 6, "ordinal": 6,
                              "ordered_identity": 6, "ordered_range": 6})
            self.assertEqual(report["failures"], [])
            self.assertEqual(len(report["native"]["groups"]), 6)
            self.assertTrue(all(g["match"] for g in report["native"]["groups"]))

    # A spaced visual name hashes as a whole, not its first word.
    def test_spaced_name_hashes_whole_name(self):
        want = model_cast._fnv1a64(b"spaced visual name")
        self.assertNotEqual(want, model_cast._fnv1a64(b"spaced"))
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=rich_models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 0)
            self.assertEqual(report["overlap"]["overall"]["identity"], 6)

    # An identity difference (obj 4242) still reports metrics.
    def test_metrics_present_despite_identity_difference(self):
        # Returns obj 4242 for main cascade 2.
        def models(view, casc):
            if (view, casc) == ("main", 2):
                return models_row(view, casc, obj=4242)
            return rich_models(view, casc)
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("roster_mismatch", codes(report))
            overall = report["overlap"]["overall"]
            self.assertEqual((overall["reference"], overall["native"]), (6, 6))
            self.assertEqual(overall["identity"], 5)
            self.assertIn("main.sun2", report["overlap"]["groups"])

    # A LOD-only difference keeps identity and the valid LOD range.
    def test_lod_only_difference_keeps_identity_and_range(self):
        # Returns lod 0.75 bits for pip cascade 0.
        def models(view, casc):
            if (view, casc) == ("pip", 0):
                return models_row(view, casc, lod_bits=f2w(0.75))
            return rich_models(view, casc)
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            overall = report["overlap"]["overall"]
            self.assertEqual(overall["identity"], 6)
            self.assertEqual(overall["range"], 6)
            self.assertEqual(overall["lod"], 5)
            self.assertIn("lod_mismatch", codes(report))


# Regression tests pair: swapped identities must not borrow.
class ModelCastRegressionTests(unittest.TestCase):
    def test_cross_list_identities_do_not_borrow(self):
        """Swapped identities across lists must not match overall."""
        pip_obj = 5 + model_cast.LISTS.index(("main", 0))
        main_obj = 5 + model_cast.LISTS.index(("pip", 0))

        # Swaps obj/name between pip and main cascade 0.
        def models(view, casc):
            if (view, casc) == ("pip", 0):
                return models_row(view, casc, obj=pip_obj,
                                  name=dyn_name("main", 0))
            if (view, casc) == ("main", 0):
                return models_row(view, casc, obj=main_obj,
                                  name=dyn_name("pip", 0))
            return rich_models(view, casc)

        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            overall = report["overlap"]["overall"]
            self.assertEqual(overall["identity"], 4)
            self.assertEqual(overall["ordered_identity"], 4)
            self.assertEqual(overall["ordered_range"], 4)
            self.assertEqual(report["overlap"]["groups"]["pip.sun0"]["identity"], 0)
            self.assertEqual(report["overlap"]["groups"]["main.sun0"]["identity"], 0)
            self.assertIn("roster_mismatch", codes(report))

    def test_empty_native_side_is_count_mismatch(self):
        """Reference rows against an empty receipt fail on length alone."""
        # Nested: dynamic 0 for pip cascade 0.
        def lines(view, casc):
            if (view, casc) == ("pip", 0):
                return sun_line(view, casc, dynamic=0)
            return sun_line(view, casc)

        # Nested: no models bytes for pip cascade 0.
        def models(view, casc):
            if (view, casc) == ("pip", 0):
                return b""
            return rich_models(view, casc)

        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), line_fn=lines,
                                         models_fn=models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("count_mismatch", codes(report))
            group = report["overlap"]["groups"]["pip.sun0"]
            self.assertEqual((group["reference"], group["native"]), (1, 0))

    # Diagnostics report cumulative counts in order.
    def test_order_diagnostic_states_cumulative_counts(self):
        # Returns obj 4242 for main cascade 2.
        def models(view, casc):
            if (view, casc) == ("main", 2):
                return models_row(view, casc, obj=4242)
            return rich_models(view, casc)

        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=models)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            details = [f["detail"] for f in report["failures"]
                       if f["code"] == "order_mismatch" and f["target"] == "overall"]
            self.assertEqual(len(details), 1)
            self.assertIn("cumulative identity 5 range 5 lod 5 matrix 5 ordinal 5",
                          details[0])


# Reference-side rejection tests; check expects exit 1.
class ModelCastReferenceTests(unittest.TestCase):
    # Writes a world and runs it expecting failure; returns the report.
    def check(self, message, *args, **kwargs):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), *args, **kwargs)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1, message)
            return report

    # Ordinal 9 in pip cascade 0 fails as dyn_roster_gap.
    def test_corrupt_ordinal_misses_roster(self):
        # Returns ordinal 9 for pip cascade 0, else 1.
        def pairs(view, casc):
            ordinal = 9 if (view, casc) == ("pip", 0) else 1
            return dyn_pair(view, casc, ordinal=ordinal)
        report = self.check("corrupt ordinal", pair_fn=pairs)
        self.assertIn("dyn_roster_gap", codes(report))

    # Duplicating main cascade 0's pair fails.
    def test_duplicate_pair(self):
        # Duplicates the pair for main cascade 0.
        def pairs(view, casc):
            made = dyn_pair(view, casc)
            if (view, casc) == ("main", 0):
                made = made + made
            return made
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), pair_fn=pairs)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("dyn_duplicate", codes(report))

    # Swapping the first two lists' pairs fails the order check.
    def test_out_of_order_lists(self):
        level = [dyn_pair(v, c) for v, c in model_cast.LISTS]
        level[0], level[1] = level[1], level[0]
        flat = [line for pair in level for line in pair]
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp),
                                         pair_fn=lambda _v, _c: [])
            text = ref.read_text(encoding="utf-8")
            start = text.index("DYNINV begin cast")
            end = text.index("DYNINV end cast")
            head, tail = text[:start], text[end:]
            total = len(flat) // 2
            ref.write_text(head + f"DYNINV begin cast {DEV} {total}\n" +
                           "\n".join(flat) + "\n" + tail, encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("dyn_out_of_order", codes(report))

    # A DYNMAT row with matrix 'unknown' is rejected.
    def test_unknown_matrix_rejected(self):
        # Replaces pip cascade 1's matrix row with 'unknown'.
        def pairs(view, casc):
            made = dyn_pair(view, casc)
            if (view, casc) == ("pip", 1):
                made[1] = "DYNMAT cast pip 1 1 unknown"
            return made
        report = self.check("unknown matrix", pair_fn=pairs)
        self.assertIn("dynmat_incomplete", codes(report))

    # A non-affine matrix (word 15 zeroed) is rejected.
    def test_non_affine_matrix(self):
        bad = list(IDENTITY_WORDS)
        bad[15] = "00000000"
        # Returns the bad matrix for main cascade 2.
        def pairs(view, casc):
            if (view, casc) == ("main", 2):
                return dyn_pair(view, casc, matrix=bad)
            return dyn_pair(view, casc)
        report = self.check("non-affine matrix", pair_fn=pairs)
        self.assertIn("dynmat_not_affine", codes(report))

    # A non-finite matrix word (0x7f800000) is rejected.
    def test_non_finite_matrix(self):
        bad = list(IDENTITY_WORDS)
        bad[0] = "7f800000"
        # Returns the bad matrix for main cascade 2.
        def pairs(view, casc):
            if (view, casc) == ("main", 2):
                return dyn_pair(view, casc, matrix=bad)
            return dyn_pair(view, casc)
        report = self.check("non-finite matrix", pair_fn=pairs)
        self.assertIn("dynmat_not_finite", codes(report))

    # Bad dynamic fields (type/pass/count/lod/object) each fail with
    # their dyn_bad_* codes.
    def test_bad_dyn_fields(self):
        cases = [("type", {"dtype": 3}, "dyn_bad_type"),
                 ("pass", {"passed": 1}, "dyn_bad_pass"),
                 ("count", {"count": 25}, "dyn_bad_range"),
                 ("lod", {"lod": "7f800000"}, "dyn_bad_lod"),
                 ("object", {"obj": "unknown"}, "dyn_bad_object"),
                 ("object-cap", {"obj": 65535}, "dyn_bad_object")]
        for label, kwargs, want in cases:
            with self.subTest(label=label):
                # Applies the case kwargs to pip cascade 0's pair.
                def pairs(view, casc, _kwargs=kwargs):
                    if (view, casc) == ("pip", 0):
                        return dyn_pair(view, casc, **_kwargs)
                    return dyn_pair(view, casc)
                with tempfile.TemporaryDirectory() as tmp:
                    ref, dump, log = write_world(Path(tmp), pair_fn=pairs)
                    code, report = run_checker(ref, dump, log)
                    self.assertEqual(code, 1, label)
                    self.assertIn(want, codes(report), label)

    # Dropping the DYNMAT main cascade-2 line (truncated pair) fails.
    def test_truncated_pair(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            text = ref.read_text(encoding="utf-8")
            lines = text.splitlines(keepends=True)
            drop = next(i for i, line in enumerate(lines)
                        if line.startswith("DYNMAT cast main 2"))
            ref.write_text("".join(lines[:drop] + lines[drop + 1:]),
                           encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("reference_malformed", codes(report))

    # End total 5 instead of 6 fails as end total mismatch.
    def test_end_total_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            text = ref.read_text(encoding="utf-8").replace(
                f"DYNINV end cast {DEV} 6", f"DYNINV end cast {DEV} 5")
            ref.write_text(text, encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("dyn_end_total_mismatch", codes(report))

    # End line dev DEV+1 fails the begin/end frame match.
    def test_begin_end_frame_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            text = ref.read_text(encoding="utf-8").replace(
                f"DYNINV end cast {DEV} 6", f"DYNINV end cast {DEV + 1} 6")
            ref.write_text(text, encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("reference_malformed", codes(report))

    # A stray DYNINV row after the block fails as reference_malformed.
    def test_stray_row_outside_block(self):
        report = self.check("stray row", ref_suffix="DYNINV cast pip 0 1\n")
        self.assertIn("reference_malformed", codes(report))

    # Start+4 in pip cascade 0 fails the slot triple check.
    def test_slot_triple_mismatch(self):
        base, start, count = slot_triple("pip", 0)
        # Returns start+4 for pip cascade 0.
        def pairs(view, casc):
            if (view, casc) == ("pip", 0):
                return dyn_pair(view, casc, start=start + 4)
            return dyn_pair(view, casc)
        report = self.check("slot triple", pair_fn=pairs)
        self.assertIn("dyn_slot_mismatch", codes(report))

    # Removing all DYNINV/DYNMAT lines (missing dynamic block) fails.
    def test_missing_dyn_block(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            text = ref.read_text(encoding="utf-8")
            keep = [line for line in text.splitlines(keepends=True)
                    if "DYNINV" not in line and "DYNMAT" not in line]
            ref.write_text("".join(keep), encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("dyn_not_found", codes(report))


# Native-side rejection tests.
class ModelCastNativeTests(unittest.TestCase):
    # Writes a world expecting failure; returns all paths and report.
    def check(self, message, *args, **kwargs):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), *args, **kwargs)
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1, message)
            return ref, dump, log, report

    # Sun dev DEV+1 fails as sun_malformed.
    def test_device_mismatch(self):
        # Returns sun rows with dev DEV+1.
        def lines(view, casc):
            return sun_line(view, casc, dev=DEV + 1)
        _, _, _, report = self.check("device", line_fn=lines)
        self.assertIn("sun_malformed", codes(report))

    # Swapping two native log rows fails the order check.
    def test_sun_out_of_order(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            rows = log.read_text(encoding="utf-8").splitlines()
            rows[1], rows[2] = rows[2], rows[1]
            log.write_text("\n".join(rows) + "\n", encoding="utf-8")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("sun_malformed", codes(report))

    # Statics 2 in pip cascade 0 fails as sun_count_mismatch.
    def test_statics_count_mismatch(self):
        # Returns statics=2 for pip cascade 0.
        def lines(view, casc):
            if (view, casc) == ("pip", 0):
                return sun_line(view, casc, statics=2)
            return sun_line(view, casc)
        _, _, _, report = self.check("statics", line_fn=lines)
        self.assertIn("sun_count_mismatch", codes(report))

    # Dropping main cascade 0's .models file fails as models_missing.
    def test_missing_models_file(self):
        _, _, _, report = self.check("missing file", drop={("main", 0)})
        self.assertIn("models_missing", codes(report))

    # Truncating pip cascade 2 models by 4 bytes fails.
    def test_truncated_models(self):
        # Truncates pip cascade 2's models bytes.
        def models(view, casc):
            data = rich_models(view, casc)
            if (view, casc) == ("pip", 2):
                data = data[:-4]
            return data
        _, _, _, report = self.check("truncated", models_fn=models)
        self.assertIn("models_truncated", codes(report))

    # Ordinal 7 (gap) in main cascade 1 fails the ordinal check.
    def test_ordinal_gap(self):
        # Returns an ordinal-7 skinned row for main cascade 1.
        def models(view, casc):
            if (view, casc) == ("main", 1):
                return models_row(view, casc, ordinal=7, influences=1, bones=1,
                                  palette=[0x3F000000] * 12)
            return rich_models(view, casc)
        _, _, _, report = self.check("ordinal gap", models_fn=models)
        self.assertIn("models_ordinal_gap", codes(report))

    # Bad native rows (lod/alpha/world cases) fail as models_row_invalid.
    def test_bad_native_rows(self):
        too_hot = f2w(2.0)
        bad_world = [0x3F800000 if i % 5 == 0 else 0 for i in range(16)]
        bad_world[15] = 0
        cases = [("lod", {"lod_bits": too_hot}, "models_row_invalid"),
                 ("alpha", {"alpha_hash": 3, "alpha_bits": 0},
                  "models_row_invalid"),
                 ("rigid-bones", {"bones": 2,
                                  "palette": [0x3F000000] * 24},
                  "models_row_invalid"),
                 ("affine", {"world": bad_world}, "models_row_invalid"),
                 ("skin", {"influences": 1, "bones": 1,
                           "palette": [0x3F000000] * 12,
                           "world": [0] * 16},
                  "models_row_invalid"),
                 ("type", {"dtype": 6}, "models_row_invalid"),
                 ("object", {"obj": 65535}, "models_row_invalid"),
                 ("count", {"count": 25}, "models_row_invalid"),
                 ("vertices", {"vertices": 0}, "models_row_invalid")]
        for label, kwargs, want in cases:
            with self.subTest(label=label):
                # Applies the case kwargs to pip cascade 0's row.
                def models(view, casc, _kwargs=kwargs):
                    if (view, casc) == ("pip", 0):
                        return models_row(view, casc, **_kwargs)
                    return rich_models(view, casc)
                with tempfile.TemporaryDirectory() as tmp:
                    ref, dump, log = write_world(Path(tmp), models_fn=models)
                    code, report = run_checker(ref, dump, log)
                    self.assertEqual(code, 1, label)
                    self.assertIn(want, codes(report), label)

    # WVP word 12 = 5.0 fails the WVP comparison.
    def test_wvp_mismatch(self):
        wvp = [0x3F800000 if i % 5 == 0 else 0 for i in range(16)]
        wvp[12] = f2w(5.0)
        # Returns the bad WVP row for pip cascade 0.
        def models(view, casc):
            if (view, casc) == ("pip", 0):
                return models_row(view, casc, wvp=wvp)
            return rich_models(view, casc)
        _, _, _, report = self.check("wvp", models_fn=models)
        self.assertIn("models_row_invalid", codes(report))

    # Four trailing bytes after main cascade 2's models fail.
    def test_trailing_words(self):
        # Appends one zero word to main cascade 2's models.
        def models(view, casc):
            data = rich_models(view, casc)
            if (view, casc) == ("main", 2):
                data = data + struct.pack("<I", 0)
            return data
        _, _, _, report = self.check("trailing", models_fn=models)
        self.assertIn("models_trailing", codes(report))

    # Mesh hash 0 fails as models_row_invalid.
    def test_zero_mesh_hash(self):
        # Returns mesh_hash 0 for pip cascade 0.
        def models(view, casc):
            if (view, casc) == ("pip", 0):
                return models_row(view, casc, mesh_hash=0)
            return rich_models(view, casc)
        _, _, _, report = self.check("mesh hash", models_fn=models)
        self.assertIn("models_row_invalid", codes(report))

    # Shrinking MODELS_MAX_BYTES to 64 trips the oversize gate.
    def test_oversize_gate(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            old = model_cast.MODELS_MAX_BYTES
            model_cast.MODELS_MAX_BYTES = 64
            try:
                code, report = run_checker(ref, dump, log)
            finally:
                model_cast.MODELS_MAX_BYTES = old
            self.assertEqual(code, 1)
            self.assertIn("models_oversize", codes(report))

    # A symlinked .models file is rejected, not followed.
    def test_symlink_models_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp))
            target = dump / f"f{PLAY}" / "pip.sun0.models"
            try:
                data = target.read_bytes()
                target.unlink()
                target.symlink_to(ref)
            except OSError as error:
                self.skipTest(f"symlinks unavailable: {error}")
            code, report = run_checker(ref, dump, log)
            self.assertEqual(code, 1)
            self.assertIn("models_unreadable", codes(report))


# CLI behaviour tests.
class ModelCastCliTests(unittest.TestCase):
    # Writes a world into the given temp dir.
    def world(self, tmp):
        return write_world(Path(tmp))

    # --play 999 (unknown) exits 2.
    def test_unknown_play_is_exit_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = self.world(tmp)
            out = Path(tmp) / "report.json"
            code, _ = run_cli(["--dump", str(dump), "--log", str(log),
                               "--reference", str(ref), "--play", "999",
                               "--route", str(Path(tmp) / "route.csv"),
                               "--output", str(out)])
            self.assertEqual(code, 2)
            self.assertFalse(out.exists())

    # A route CSV missing the dev column exits 2.
    def test_missing_route_column_is_exit_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = self.world(tmp)
            bad = Path(tmp) / "bad.csv"
            with bad.open("w", encoding="utf-8", newline="") as stream:
                writer = csv.writer(stream)
                writer.writerow(["play_frame"])
                writer.writerow([PLAY])
            code, _ = run_cli(["--dump", str(dump), "--log", str(log),
                               "--reference", str(ref), "--play", str(PLAY),
                               "--route", str(bad)])
            self.assertEqual(code, 2)

    # --dump pointing at a file (not a directory) exits 2.
    def test_dump_must_be_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = self.world(tmp)
            code, _ = run_cli(["--dump", str(ref), "--log", str(log),
                               "--reference", str(ref), "--play", str(PLAY),
                               "--route", str(Path(tmp) / "route.csv")])
            self.assertEqual(code, 2)

    # A missing reference file exits 2.
    def test_missing_reference_is_exit_2(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = self.world(tmp)
            code, _ = run_cli(["--dump", str(dump), "--log", str(log),
                               "--reference", str(Path(tmp) / "absent.log"),
                               "--play", str(PLAY),
                               "--route", str(Path(tmp) / "route.csv")])
            self.assertEqual(code, 2)

    # Without --output the JSON report goes to stdout.
    def test_stdout_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            ref, dump, log = write_world(Path(tmp), models_fn=rich_models)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = model_cast.main(
                    ["--dump", str(dump), "--log", str(log),
                     "--reference", str(ref), "--play", str(PLAY),
                     "--route", str(Path(tmp) / "route.csv")])
            self.assertEqual(code, 0)
            report = json.loads(out.getvalue())
            self.assertEqual(report["status"], "valid")


if __name__ == "__main__":
    unittest.main()


# Runs model_cast.main on a world, returning (exit code, report).
def run_checker(ref, dump, log, play=PLAY, route=None):
    out = ref.parent / "report.json"
    route_path = Path(route) if route is not None else ref.parent / "route.csv"
    code = model_cast.main(["--dump", str(dump), "--log", str(log),
                            "--reference", str(ref), "--play", str(play),
                            "--route", str(route_path),
                            "--output", str(out)])
    return code, json.loads(out.read_text(encoding="utf-8"))


# Runs main capturing stderr/SystemExit, returning the exit code.
def run_cli(args):
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        try:
            code = model_cast.main(args)
        except SystemExit as stop:
            code = stop.code
    return code, err.getvalue()


# Failure codes of a report, in order.
def codes(report):
    return [failure["code"] for failure in report["failures"]]
