"""N4.4 material-gap checker synthetic positive/negative controls. glm-5.3-flash.
Foliage-aware sample validation regressions (per-side main.trees receipt via
check_view_rows, corrupted tree receipt): mistral-large-4-0."""
import json
import struct
import tempfile
import unittest
from collections import Counter
from pathlib import Path

from check_live_cordon import level_catalog

import check_material_gaps as mg
import level_texture

TS = "[26.12.26 10:00:00.000] [Render] "

ENTRIES = [
    b"",                                           # shader 0 must be empty
    b"default/textures\\wall",                     # 1 Base
    b"levels\\l01_escape_terrain/terrain\\ter",    # 2 Terrain
    b"def_shaders\\def_aref_noblend/flora\\leaf",  # 3 Cutout (alpha_ref 128/255)
    b"flora\\leaf_wave/flora\\leaf",               # 4 Cutout (default 0.5)
    b"effects\\wallmarkblend/effects\\mark",       # 5 Diagnostic
    b"flora\\trunk_wave/trunk",                    # 6 Base (foliage contract B)
    b"def_shaders\\def_objects_lod/lod",           # 7 Base (foliage contract B)
    b"effects\\glow/effects\\glow",                # 8 Diagnostic, no visual
]
SHADERS_LTX = (
    "[levels\\l01_escape_terrain]\n"
    "class = BmmDold\n"
    "r2_r = detail\\earth\n"
    "r2_g = detail\\grass\n"
    "r2_b = detail\\sand\n"
    "r2_a = detail\\gravel\n"
    "[def_shaders\\def_aref_noblend]\n"
    "alpha_ref = 128\n"
)

VISUAL_SHADERS = [1, 2, 5, 5, 1]  # visual i references shader VISUAL_SHADERS[i]


# Prepends a little-endian chunk type and payload length to binary fixture data.
def chunk(ty, payload):
    return struct.pack("<II", ty, len(payload)) + payload


DECL_ELEM = struct.pack("<HHBBBB", 0, 0, 2, 0, 0, 0)        # FLOAT3 position, stride 12
DECL_SENTINEL = struct.pack("<HHBBBB", 0xFF, 0, 17, 0, 0, 0)


# Builds a visual header and six-word geometry chunk for the supplied shader and type.
def visual_entry(shader, typ=0):
    header = bytes([0, typ]) + struct.pack("<H", shader)
    return chunk(1, header) + chunk(21, struct.pack("<6I", 0, 0, 4, 0, 0, 6))


# Builds one vertex/index geometry pair with a float3 declaration, sentinel, four vertices, and six indices.
def geom_bytes():
    vb = chunk(9, struct.pack("<I", 1) + DECL_ELEM + DECL_SENTINEL
               + struct.pack("<I", 4) + b"\x00" * 48)
    ib = chunk(10, struct.pack("<I", 1) + struct.pack("<I", 6)
               + struct.pack("<6H", 0, 1, 2, 3, 2, 1))
    return vb + ib


# Writes level, level.geom, level.geomx, and cp1251 shaders.ltx fixtures with optional table mutations.
def synthetic_raw(root, entries=ENTRIES, shaders_ltx=SHADERS_LTX, visual_shaders=VISUAL_SHADERS):
    root.mkdir(parents=True, exist_ok=True)
    table = struct.pack("<I", len(entries)) + b"\x00".join(entries) + b"\x00"
    visuals = b"".join(chunk(i, visual_entry(shader)) for i, shader in enumerate(visual_shaders))
    (root / "level").write_bytes(chunk(2, table) + chunk(3, visuals))
    (root / "level.geom").write_bytes(geom_bytes())
    (root / "level.geomx").write_bytes(geom_bytes())
    (root / "shaders.ltx").write_bytes(shaders_ltx.encode("cp1251"))
    return root


# Creates n play frames at device 397 onward with a fixed draw count.
def make_frames(n=4, draws=8):
    return [{"play": i, "dev": 397 + i, "draws": draws} for i in range(n)]


# Associates specified gap rows with each frame's device record.
def make_groups(frames, spec):
    return [{"dev": frame["dev"], "rows": [tuple(r) for r in spec.get(frame["play"], [])]}
            for frame in frames]


# Emits CORDONGAP rows followed by per-frame CORDONGAPS counts, with an optional log prefix.
def gap_text(groups, prefix=""):
    lines = []
    for group in groups:
        for ordinal, visual, material in group["rows"]:
            lines.append(f"{prefix}CORDONGAP {group['dev']} main {ordinal} {visual} {material}")
        lines.append(f"{prefix}CORDONGAPS {group['dev']} main {len(group['rows'])}")
    return "\n".join(lines) + "\n"


# Builds the diagnostic material model and checks shader classification and malformed source rejection.
class Model(unittest.TestCase):
    # Creates the shared raw fixture and diagnostic model.
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.raw = synthetic_raw(Path(cls._tmp.name) / "raw")
        cls.model = mg.diagnostic_model(cls.raw)

    # Cleans the shared model fixture.
    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    # Requires diagnostic IDs [5,8], their families/visuals, shader mapping, and source counts.
    def test_positive(self):
        self.assertEqual(self.model["diagnostic_ids"], [5, 8])
        self.assertEqual([m["family"] for m in self.model["materials"]],
                         ["effects\\wallmarkblend", "effects\\glow"])
        self.assertEqual(self.model["materials"][0]["visuals"], [2, 3])
        self.assertEqual(self.model["materials"][1]["visuals"], [])
        self.assertEqual(self.model["shader_of_visual"][3], 5)
        self.assertEqual(self.model["source"]["shaders"], len(ENTRIES))
        self.assertEqual(self.model["source"]["visuals"], len(VISUAL_SHADERS))

    # Pins diagnostic, base, cutout, and terrain kinds for shaders 2, 4, 5, 6, 7, and 8.
    def test_kinds_cover_all_shaders(self):
        self.assertEqual(self.model["kinds"][5], level_texture.KIND_DIAGNOSTIC)
        self.assertEqual(self.model["kinds"][8], level_texture.KIND_DIAGNOSTIC)
        self.assertEqual(self.model["kinds"][6], level_texture.KIND_BASE)
        self.assertEqual(self.model["kinds"][7], level_texture.KIND_BASE)
        self.assertEqual(self.model["kinds"][4], level_texture.KIND_CUTOUT)
        self.assertEqual(self.model["kinds"][2], level_texture.KIND_TERRAIN)

    # Deletes shaders.ltx and requires diagnostic-model construction to fail.
    def test_missing_shaders_ltx_rejected(self):
        root = synthetic_raw(Path(self._tmp.name) / "noltx")
        (root / "shaders.ltx").unlink()
        with self.assertRaisesRegex(ValueError, "Diagnostic model"):
            mg.diagnostic_model(root)

    # Replaces a shader entry with noslash and requires diagnostic-model rejection.
    def test_corrupt_shader_table_rejected(self):
        root = synthetic_raw(Path(self._tmp.name) / "noslash",
                             entries=ENTRIES[:5] + [b"noslash"] + ENTRIES[6:])
        with self.assertRaisesRegex(ValueError, "Diagnostic model"):
            mg.diagnostic_model(root)

    # Uses visual shader 99 and requires an out-of-range diagnostic-model error.
    def test_visual_shader_out_of_range_rejected(self):
        root = synthetic_raw(Path(self._tmp.name) / "oor")
        table = struct.pack("<I", len(ENTRIES)) + b"\x00".join(ENTRIES) + b"\x00"
        (root / "level").write_bytes(chunk(2, table) + chunk(3, chunk(0, visual_entry(99))))
        with self.assertRaisesRegex(ValueError, "Diagnostic model"):
            mg.diagnostic_model(root)

    # Requires a preparsed, range-checked catalog to produce the same model.
    def test_preparsed_catalog_accepted(self):
        catalog = level_catalog.parse_level_sources(self.raw)
        level_catalog.check_ranges(catalog)
        self.assertEqual(mg.diagnostic_model(self.raw, catalog), self.model)


# Checks gap-stream parsing, ordering, counts, and corruption diagnostics.
class Stream(unittest.TestCase):
    # Creates four default frames for stream cases.
    def setUp(self):
        self.frames = make_frames()

    # Accepts identical groups with and without timestamp prefixes.
    def test_positive_with_and_without_timestamps(self):
        groups = make_groups(self.frames, {0: [(1, 2, 5), (4, 3, 5)], 2: [(0, 3, 5)]})
        self.assertEqual(mg.parse_gap_stream(gap_text(groups), self.frames, "r4"), groups)
        self.assertEqual(mg.parse_gap_stream(gap_text(groups, prefix=TS), self.frames, "vk"), groups)

    # Accepts an empty row set for every frame.
    def test_positive_all_empty(self):
        groups = make_groups(self.frames, {})
        self.assertEqual(mg.parse_gap_stream(gap_text(groups), self.frames, "vk"), groups)

    # Yields twelve malformed stream cases covering numeric grammar, counts, order, truncation, and missing groups.
    def corrupt_cases(self):
        base = make_groups(self.frames, {0: [(1, 2, 5)], 1: [(2, 3, 5)]})
        text = gap_text(base)
        yield from (
            ("leading zero", text.replace(" main 1 2 5", " main 01 2 5"), "leading zero"),
            ("summary leading zero", text.replace("CORDONGAPS 397 main 1", "CORDONGAPS 397 main 01"),
             "leading zero"),
            ("suffix", text.replace(" main 1 2 5", " main 1 2 5u"), "corrupt CORDONGAP"),
            ("wrong literal", text.replace("CORDONGAP 397 main", "CORDONGAP 397 world"),
             "corrupt CORDONGAP"),
            ("extra summary token", text.replace("CORDONGAPS 399 main 0", "CORDONGAPS 399 main 0 7"),
             "corrupt CORDONGAP"),
            ("count mismatch", text.replace("CORDONGAPS 398 main 1", "CORDONGAPS 398 main 2"), "count"),
            ("row dev mismatch", text.replace("CORDONGAP 397 main", "CORDONGAP 398 main"), "disagrees"),
            ("duplicate summary", text + "CORDONGAPS 398 main 0\n", "out of play order"),
            ("corrupt row", text + "CORDONGAP 397 main x 2 5\n", "corrupt CORDONGAP"),
            ("truncated group", text[: text.index("CORDONGAPS 398")], "CORDONGAPS missing"),
            ("missing group", gap_text(base[:-1]), "groups !="),
            ("empty stream", "", "groups !="),
        )

    # Requires every corrupt_cases variant to raise its expected ValueError pattern.
    def test_corruptions(self):
        for name, bad, pattern in self.corrupt_cases():
            with self.subTest(case=name), self.assertRaisesRegex(ValueError, pattern):
                mg.parse_gap_stream(bad, self.frames, "vk")


# Checks diagnostic gap rows against frame, shader, and draw constraints.
class GapChecks(unittest.TestCase):
    # Creates frames, visual-to-shader mapping, and diagnostic set {5}.
    def setUp(self):
        self.frames = make_frames()
        self.shader_of_visual = {2: 5, 3: 5, 4: 1}
        self.diagnostic = frozenset({5})

    # Accepts three valid diagnostic gap rows across two frames.
    def test_positive(self):
        groups = make_groups(self.frames, {0: [(1, 2, 5), (3, 3, 5)], 1: [(6, 2, 5)]})
        self.assertEqual(
            mg.check_gaps(groups, self.frames, self.shader_of_visual, self.diagnostic, "vk"), 3)

    # Yields eight mutations for device order, ordinals, shader kind, and visual identity.
    def negative_cases(self):
        # Builds groups from spec and optionally changes one group's device to 500.
        def mutate(spec, dev_of=None):
            groups = make_groups(self.frames, spec)
            if dev_of is not None:
                groups[dev_of] = dict(groups[dev_of], dev=500)
            return groups
        yield from (
            ("dev mismatch", mutate({1: [(1, 2, 5)]}, dev_of=1), "gap dev"),
            ("ordinal descending", mutate({0: [(3, 2, 5), (1, 3, 5)]}), "ordinal"),
            ("ordinal repeated", mutate({0: [(2, 2, 5), (2, 3, 5)]}), "ordinal"),
            ("ordinal beyond draws", mutate({0: [(8, 2, 5)]}), "beyond draws"),
            ("packed shader mismatch", mutate({0: [(1, 2, 4)]}), "packed shader id"),
            ("not diagnostic", mutate({0: [(1, 4, 1)]}), "not Diagnostic"),
            ("repeated visual", mutate({0: [(1, 2, 5), (4, 2, 5)]}), "repeated visual"),
            ("unknown visual", mutate({0: [(1, 9, 5)]}), "not in raw catalog"),
        )

    # Requires every negative case to raise its expected gap-validation error.
    def test_negatives(self):
        for name, groups, pattern in self.negative_cases():
            with self.subTest(case=name), self.assertRaisesRegex(ValueError, pattern):
                mg.check_gaps(groups, self.frames, self.shader_of_visual, self.diagnostic, "vk")


# Checks span merging, expansion, ordering, and digest stability.
class Spans(unittest.TestCase):
    # Builds enough frames for spec and returns them with their grouped rows.
    def groups_with(self, spec):
        frames = make_frames(max(spec) + 1 if spec else 1)
        return frames, make_groups(frames, spec)

    # Merges adjacent plays 2-4 into visual 7 span [2,4,3].
    def test_merge_adjacent_same_ordinal(self):
        _, groups = self.groups_with({2: [(3, 7, 5)], 3: [(3, 7, 5)], 4: [(3, 7, 5)]})
        self.assertEqual(mg.build_spans(groups), {7: [[2, 4, 3]]})

    # Keeps adjacent plays separate when ordinals change from 3 to 4.
    def test_adjacent_different_ordinal_not_merged(self):
        _, groups = self.groups_with({2: [(3, 7, 5)], 3: [(4, 7, 5)]})
        self.assertEqual(mg.build_spans(groups), {7: [[2, 2, 3], [3, 3, 4]]})

    # Keeps nonadjacent plays 2 and 4 as separate spans for the same ordinal.
    def test_same_ordinal_non_adjacent_not_merged(self):
        _, groups = self.groups_with({2: [(3, 7, 5)], 4: [(3, 7, 5)]})
        self.assertEqual(mg.build_spans(groups), {7: [[2, 2, 3], [4, 4, 3]]})

    # Requires build_spans followed by expand_spans to reproduce observed draws and pass lossless verification.
    def test_lossless_round_trip(self):
        _, groups = self.groups_with({0: [(1, 2, 5)], 1: [(1, 2, 5)], 3: [(4, 3, 5), (5, 2, 5)]})
        self.assertEqual(mg.expand_spans(mg.build_spans(groups)), mg.observed_draws(groups))
        mg.verify_lossless(groups)

    # Rejects overlapping spans [1,3,2] and [2,4,5].
    def test_overlap_rejected(self):
        with self.assertRaisesRegex(ValueError, "overlap"):
            mg.expand_spans({7: [[1, 3, 2], [2, 4, 5]]})

    # Rejects spans whose start plays are out of order.
    def test_disorder_rejected(self):
        with self.assertRaisesRegex(ValueError, "overlap"):
            mg.expand_spans({7: [[3, 3, 2], [1, 2, 5]]})

    # Requires timestamped and unprefixed streams to share a digest, then changes that digest after adding a row.
    def test_stream_digest_format_independent(self):
        groups = make_groups(make_frames(), {0: [(1, 2, 5)]})
        a = mg.parse_gap_stream(gap_text(groups), make_frames(), "r4")
        b = mg.parse_gap_stream(gap_text(groups, prefix=TS), make_frames(), "vk")
        self.assertEqual(mg.stream_digest(a), mg.stream_digest(b))
        b[0]["rows"] = b[0]["rows"] + [(2, 3, 5)]
        self.assertNotEqual(mg.stream_digest(a), mg.stream_digest(b))


ROW_A = (0, 7, 5, 0, 0, 32, 0, 3, 0, 3)   # diagnostic material 5
ROW_B = (1, 8, 1, 0, 0, 32, 3, 3, 3, 3)   # Base material 1
ROW_C = (0, 9, 5, 0, 0, 32, 0, 3, 0, 3)   # diagnostic material 5, other visual
VALID = {ROW_A[1:], ROW_B[1:], ROW_C[1:]}
KINDS = {5: level_texture.KIND_DIAGNOSTIC, 1: level_texture.KIND_BASE}
# No tree-typed visuals in these synthetic rows: an empty tree model with the
# row visuals registered as non-tree types satisfies check_view_rows.
MODEL = {"visual_types": {7: 0, 8: 0, 9: 0}, "trees": {}, "vbs": [], "ibs": []}


# Serializes packed rows as ASCII decimal words with trailing newlines.
def issued_bytes(rows):
    return "".join(" ".join(map(str, row)) + "\n" for row in rows).encode("ascii")


# Builds play-50/device-447 frame metadata and hashes the packed issued rows.
def frame_for(rows):
    return {"play": 50, "dev": 447, "draws": len(rows), "progressive": 0, "empty": 0,
            "issued": level_catalog.fnv1a64(b"".join(struct.pack("<10I", *r) for r in rows))}


# Checks sampled issued/tree receipts and their binding to frame digests.
class Samples(unittest.TestCase):
    # Builds valid, alternate, corrupt, and missing receipt folders plus the shared frame.
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        base = Path(cls._tmp.name)
        for name, rows in (("a", (ROW_A, ROW_B)), ("b", (ROW_A, ROW_B)), ("c", (ROW_C, ROW_B))):
            folder = base / name / "world" / "f50"
            folder.mkdir(parents=True)
            (folder / "main.issued").write_bytes(issued_bytes(rows))
            (folder / "main.trees").write_bytes(b"")
        bad = base / "d" / "world" / "f50"
        bad.mkdir(parents=True)
        (bad / "main.issued").write_bytes(b"\n")
        (bad / "main.trees").write_bytes(b"")
        corrupt = base / "e" / "world" / "f50"
        corrupt.mkdir(parents=True)
        (corrupt / "main.issued").write_bytes(issued_bytes((ROW_A, ROW_B)))
        (corrupt / "main.trees").write_bytes(b"\xde\xad\xbe\xef not a trees receipt")
        missing = base / "g" / "world" / "f50"
        missing.mkdir(parents=True)
        (missing / "main.issued").write_bytes(issued_bytes((ROW_A, ROW_B)))
        cls.folders = {"r4": base / "a", "vk": base / "b"}
        cls.alt = {"r4": base / "a", "vk": base / "c"}
        cls.corrupt_trees = {"r4": base / "a", "vk": base / "e"}
        cls.missing_trees = {"r4": base / "a", "vk": base / "g"}
        cls.frame = frame_for((ROW_A, ROW_B))

    # Cleans the shared sample folders.
    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    # Calls check_sample_play for play 50 with the supplied folders, rows, and optional frame.
    def check(self, folders, group_rows, frame=None):
        return mg.check_sample_play(folders, 50, group_rows, frame or self.frame,
                                    KINDS, VALID, set(), MODEL)

    # Requires one gap row, two issued rows, and main.issued in the capture hashes.
    def test_positive(self):
        sample = self.check(self.folders, {"r4": [(0, 7, 5)], "vk": [(0, 7, 5)]})
        self.assertEqual(sample["gap_rows"], 1)
        self.assertEqual(sample["rows"], [[0, 7, 5]])
        self.assertEqual(sample["r4"]["issued_rows"], 2)
        self.assertIn("main.issued", sample["vk"]["capture_sha256"])

    # Requires both sides agreeing on the wrong Base row to fail against the diagnostic issued receipt.
    def test_both_sides_identically_wrong_vs_receipt(self):
        # r4 and vk agree with each other but claim the Base row and omit the
        # diagnostic row that main.issued actually contains: must still fail.
        with self.assertRaisesRegex(ValueError, "differ from the diagnostic main.issued"):
            self.check(self.folders, {"r4": [(1, 8, 1)], "vk": [(1, 8, 1)]})

    # Requires visual 8 at ordinal 0 to disagree with the issued diagnostic row.
    def test_wrong_visual_at_ordinal(self):
        with self.assertRaisesRegex(ValueError, "differ from the diagnostic main.issued"):
            self.check(self.folders, {"r4": [(0, 8, 5)], "vk": [(0, 8, 5)]})

    # Requires empty gap rows on both sides to fail when the receipt contains a diagnostic row.
    def test_missing_diagnostic_row(self):
        with self.assertRaisesRegex(ValueError, "differ from the diagnostic main.issued"):
            self.check(self.folders, {"r4": [], "vk": []})

    # Requires divergent side receipts to fail the shared issued-digest binding before list comparison.
    def test_divergent_side_receipt_bound(self):
        # A side whose issued rows diverge never reaches the list compare: its
        # receipt digest is bound to the shared CORDONLIVE frame first.
        with self.assertRaisesRegex(ValueError, "issued digest"):
            self.check(self.alt, {"r4": [(0, 7, 5)], "vk": [(0, 9, 5)]})

    # Requires malformed main.issued bytes to be rejected.
    def test_corrupt_issued_rejected(self):
        base = Path(self._tmp.name)
        with self.assertRaisesRegex(ValueError, "main.issued rejected"):
            self.check({"r4": base / "d", "vk": base / "a"}, {"r4": [], "vk": [(0, 7, 5)]})

    # Replaces the frame issued digest with zeros and requires a digest-binding error.
    def test_receipt_digest_binding(self):
        frame = dict(self.frame, issued="0" * 16)
        with self.assertRaisesRegex(ValueError, "issued digest"):
            self.check(self.folders, {"r4": [(0, 7, 5)], "vk": [(0, 7, 5)]}, frame)

    # Requires garbage main.trees bytes to fail before row-list comparison.
    def test_corrupt_tree_receipt_rejected(self):
        # A well-formed issued view whose main.trees bytes are garbage must
        # fail closed in the tree receipt, before the list compare.
        with self.assertRaisesRegex(ValueError, "trees"):
            self.check(self.corrupt_trees, {"r4": [(0, 7, 5)], "vk": [(0, 7, 5)]})

    # Requires a missing main.trees file to be rejected.
    def test_missing_tree_receipt_rejected(self):
        with self.assertRaisesRegex(ValueError, "main.trees missing"):
            self.check(self.missing_trees, {"r4": [(0, 7, 5)], "vk": [(0, 7, 5)]})


# Checks report totals, spans, strict JSON, and aggregate digest binding.
class Report(unittest.TestCase):
    # Builds the shared model, groups, samples, and run hashes for report tests.
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory()
        cls.model = mg.diagnostic_model(synthetic_raw(Path(cls._tmp.name) / "raw"))
        cls.frames = make_frames(4)
        cls.spec = {0: [(1, 2, 5)], 2: [(2, 3, 5), (4, 2, 5)]}
        cls.groups = make_groups(cls.frames, cls.spec)
        cls.samples = {50: {"gap_rows": 1, "rows": [[1, 2, 5]]}}
        cls.runs = {"r4": {"log_sha256": "a" * 64}, "vk": {"log_sha256": "b" * 64},
                    "stream_sha256": {"r4": "c" * 64, "vk": "d" * 64}}

    # Cleans the shared report fixture.
    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    # Assembles and finalizes a report with optional replacement groups.
    def build(self, groups=None):
        return mg.finalize_report(mg.assemble_report(
            self.model, self.groups if groups is None else groups, self.samples, self.runs,
            8, Counter({0: 2, 1: 3, 2: 1, 3: 2})))

    # Pins diagnostic materials 5 and 8, affected draws, spans, and all report totals.
    def test_materials_totals_and_spans(self):
        report = self.build()
        self.assertEqual([m["id"] for m in report["diagnostic_materials"]], [5, 8])
        self.assertEqual(report["diagnostic_materials"][0],
                         {"id": 5, "family": "effects\\wallmarkblend",
                          "visuals": [2, 3], "affected_draws": 3})
        self.assertEqual(report["diagnostic_materials"][1]["affected_draws"], 0)
        self.assertEqual(report["unused_diagnostic_materials"], [8])
        self.assertEqual(report["spans"], {"2": [[0, 0, 1], [2, 2, 4]], "3": [[2, 2, 2]]})
        totals = report["totals"]
        self.assertEqual(totals["play_frames"], 4)
        self.assertEqual(totals["affected_draws"], 3)
        self.assertEqual(totals["frames_with_gaps"], 2)
        self.assertEqual(totals["affected_visuals"], 2)
        self.assertEqual(totals["spans"], 3)
        self.assertEqual(totals["diagnostic_materials"], 2)
        self.assertEqual(totals["diagnostic_materials_used"], 1)
        self.assertEqual(totals["bind_rows"], 8)
        self.assertEqual(totals["bind_kinds"], {"0": 2, "1": 3, "2": 1, "3": 2})

    # Requires strict JSON to exclude temporary and Windows paths and include aggregate_sha256.
    def test_strict_json_without_private_paths(self):
        report = self.build()
        text = json.dumps(report, indent=2, allow_nan=False)
        self.assertNotIn(str(self._tmp.name), text)
        self.assertNotIn(":\\", text)
        self.assertIn("aggregate_sha256", report)

    # Requires identical inputs to share an aggregate digest and an added gap row to change it.
    def test_aggregate_digest_binds_content(self):
        self.assertEqual(self.build()["aggregate_sha256"], self.build()["aggregate_sha256"])
        drifted = make_groups(self.frames, {**self.spec, 1: [(6, 2, 5)]})
        self.assertNotEqual(self.build(drifted)["aggregate_sha256"], self.build()["aggregate_sha256"])


if __name__ == "__main__":
    unittest.main()
