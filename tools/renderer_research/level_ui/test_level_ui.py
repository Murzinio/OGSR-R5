#!/usr/bin/env python3
"""Synthetic unit tests for level_ui.py (N6 M4 worker E). All fixtures generated in memory.

Author: Mistral Vibe (mistral-large-4-0-1, T3 Code).

Run: py -3.11 -B -m unittest discover -s . -p "test_*.py"

Covers the synthetic positives (valid foreground after shadow, movie first in menu,
same-frame either order of LEVELIVE present vs LEVELUI) and negatives (rehashed wrong
order, wrong alpha mutation, orphan/mismatched refs, error rows, inventory drift), so
reordering and alpha mutations are caught even when native and reference agree.
"""

from __future__ import annotations

import json
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np

import level_ui

W, H = 64, 48
FRAMES = [100, 101]
STAMP = "14.12.26 00:46:13.333"
TID = "96528"


# FNV-1a64 of data via the module under test.
def fnv(data):
    return level_ui.fnv1a64(data)


# Seeded random RGBA image bytes (h x w x 4).
def make_image(w, h, seed):
    rng = np.random.default_rng(seed)
    return rng.integers(0, 256, size=(h, w, 4), dtype=np.uint8).tobytes()


def draw_record(ordinal, role, shadow, clip, name, image, verts):
    """Build one 14-word-header draw record; verts are (x, y, color, u, v) with float xyuv."""
    if role == level_ui.ROLE_RETICLE:
        nh = iw = ih = ihash = 0
    else:
        nh = fnv(name.encode("utf-8"))
        iw, ih, ihash = image
    words = [ordinal, role, shadow, *clip,
             nh & 0xFFFFFFFF, nh >> 32, iw, ih, ihash & 0xFFFFFFFF, ihash >> 32, len(verts)]
    for x, y, color, u, v in verts:
        words += [struct.unpack("<I", struct.pack("<f", x))[0],
                  struct.unpack("<I", struct.pack("<f", y))[0],
                  color,
                  struct.unpack("<I", struct.pack("<f", u))[0],
                  struct.unpack("<I", struct.pack("<f", v))[0]]
    return struct.pack(f"<{len(words)}I", *words)


# One triangle: three (x, y, colour, u, v) vertices.
def tri(x=1.0, y=2.0, color=0xFF112233):
    return [(x, y, color, 0.0, 0.0), (x + 1, y, color, 1.0, 0.0), (x, y + 1, color, 0.0, 1.0)]


# Concatenates draw records into one receipt blob.
def build_receipt(draws):
    return b"".join(draws)


# The game frame's draw records (artwork, glyph, reticle).
def game_draws(img_art, img_font, clip_second=None, shadow_after=False):
    recs = [
        (level_ui.ROLE_ARTWORK, 0, (0, 0, W, H), "hud\\default", img_art, tri() * 2),
        (level_ui.ROLE_ARTWORK, 0, clip_second or (0, 0, W, H), "hud\\default", img_art, tri()),
        (level_ui.ROLE_GLYPH, 1, (4, 4, 40, 20), "hud_font", img_font, tri() * 2),
        (level_ui.ROLE_GLYPH, 0, (4, 4, 40, 20), "hud_font", img_font, tri() * 2),
        (level_ui.ROLE_RETICLE, 0, (0, 0, W, H), "", None,
         [(10.0, 10.0, 0xFFFFFFFF, 0.0, 0.0), (20.0, 20.0, 0xFFFFFFFF, 1.0, 1.0)]),
    ]
    if shadow_after:
        recs[2], recs[3] = recs[3], recs[2]
    return [draw_record(i, *r) for i, r in enumerate(recs)]


# The menu frame's draw records (movie first).
def menu_draws(img_movie, img_art, img_font):
    return [
        draw_record(0, level_ui.ROLE_MOVIE, 0, (0, 0, W, H), "hud_movie", img_movie, tri() * 2),
        draw_record(1, level_ui.ROLE_ARTWORK, 0, (0, 0, W, H), "hud\\default", img_art, tri()),
        draw_record(2, level_ui.ROLE_GLYPH, 1, (4, 4, 40, 20), "hud_font", img_font, tri() * 2),
        draw_record(3, level_ui.ROLE_GLYPH, 0, (4, 4, 40, 20), "hud_font", img_font, tri() * 4),
    ]


# Formats one LEVELUI log line.
def ui_line(dev, mode, draws_count, digest, issued, issued_digest, sample):
    return (f"LEVELUI {dev} {mode} {W} {H} {draws_count} {digest} {issued} "
            f"{issued_digest} {sample}")


# Formats one LEVELUIREF log line.
def ref_line(dev, issued, issued_digest):
    return f"LEVELUIREF {dev} {issued} {issued_digest}"


# Prefixes a log line with the fixture timestamp and thread id.
def decorate(line):
    return f"[{STAMP}] [{TID}] {line}"


def build_case(tmp, *, game_order=None, displaced_pair=False, before_alpha=255, after_alpha=255,
               menu_black=True, after_eq_ref=True, with_ref=True, extra_file=None,
               missing_image=False, log_lines=None, frames=FRAMES, require_menu=True,
               drop_reticle=False, digest_override=None, menu_mode_dev101="menu",
               tinted_pair=False, tinted_swapped=False, tinted_cross=False, role7=False):
    """Assemble a full synthetic log + dump; returns (log_text, dump_root)."""
    img_art = make_image(8, 8, 1)
    img_font = make_image(16, 16, 2)
    img_movie = make_image(8, 4, 3)
    art = (8, 8, fnv(img_art))
    font = (16, 16, fnv(img_font))
    movie = (8, 4, fnv(img_movie))

    gd = game_draws(art, font, clip_second=(2, 2, 30, 20),
                    shadow_after=(game_order == "shadow_after"))
    if displaced_pair:
        # A valid adjacent pair plus a displaced shadow (moved after the reticle):
        # the displaced shadow must be rejected even in a multi-pair frame.
        recs = [
            (level_ui.ROLE_ARTWORK, 0, (0, 0, W, H), "hud\\default", art, tri() * 2),
            (level_ui.ROLE_ARTWORK, 0, (2, 2, 30, 20), "hud\\default", art, tri()),
            (level_ui.ROLE_GLYPH, 1, (4, 4, 40, 20), "hud_font", font, tri() * 2),
            (level_ui.ROLE_GLYPH, 0, (4, 4, 40, 20), "hud_font", font, tri() * 2),
            (level_ui.ROLE_RETICLE, 0, (0, 0, W, H), "", None,
             [(10.0, 10.0, 0xFFFFFFFF, 0.0, 0.0), (20.0, 20.0, 0xFFFFFFFF, 1.0, 1.0)]),
            (level_ui.ROLE_GLYPH, 1, (4, 4, 40, 20), "hud_font", font, tri() * 2),
        ]
        gd = [draw_record(i, *r) for i, r in enumerate(recs)]
    if drop_reticle:
        gd = gd[:4]
    if tinted_pair or tinted_swapped or tinted_cross or role7:
        tshadow = (level_ui.ROLE_TINTEDGLYPH, 1, (4, 4, 40, 20), "hud_tint", font, tri() * 2)
        tfore = (level_ui.ROLE_TINTEDGLYPH, 0, (4, 4, 40, 20), "hud_tint", font, tri() * 2)
        if tinted_swapped:
            extra = [tfore, tshadow]
        elif tinted_cross:
            # TintedGlyph shadow followed by a Glyph foreground: not a same-role pair.
            extra = [tshadow, (level_ui.ROLE_GLYPH, 0, (4, 4, 40, 20), "hud_font", font, tri() * 2)]
        else:
            extra = [tshadow, tfore]
        if role7:
            extra.append((7, 0, (0, 0, W, H), "hud_bad", art, tri()))
        gd = gd + [draw_record(len(gd) + i, *r) for i, r in enumerate(extra)]
    md = menu_draws(movie, art, font)

    receipt100 = build_receipt(gd)
    receipt101 = build_receipt(md)
    dig100 = level_ui.hex16(fnv(receipt100))
    dig101 = level_ui.hex16(fnv(receipt101))
    if digest_override:
        dig100 = digest_override

    before100 = np.zeros((H, W, 4), dtype=np.uint8)
    before100[:, :, 0] = 17
    before100[:, :, 3] = before_alpha
    after100 = before100.copy()
    after100[0, 0] = (200, 100, 50, after_alpha)
    before101 = np.zeros((H, W, 4), dtype=np.uint8)
    before101[:, :, 3] = 255
    if not menu_black:
        before101[:, :, 1] = 9
    after101 = before101.copy()
    after101[5, 5] = (1, 2, 3, 255)
    ref100 = after100.tobytes() if after_eq_ref else (after100 + 1).tobytes()
    ref101 = after101.tobytes() if after_eq_ref else (after101 + 1).tobytes()

    root = Path(tmp) / "dump"
    (root / "images").mkdir(parents=True)
    (root / "d100").mkdir()
    (root / "d101").mkdir()
    (root / "d100" / "draws.bin").write_bytes(receipt100)
    (root / "d100" / "before.raw").write_bytes(before100.tobytes())
    (root / "d100" / "after.raw").write_bytes(after100.tobytes())
    if with_ref:
        (root / "d100" / "reference.raw").write_bytes(ref100)
        (root / "d101" / "reference.raw").write_bytes(ref101)
    (root / "d101" / "draws.bin").write_bytes(receipt101)
    (root / "d101" / "before.raw").write_bytes(before101.tobytes())
    (root / "d101" / "after.raw").write_bytes(after101.tobytes())
    if not missing_image:
        (root / "images" / f"{level_ui.hex16(art[2])}.rgba").write_bytes(img_art)
        (root / "images" / f"{level_ui.hex16(font[2])}.rgba").write_bytes(img_font)
        (root / "images" / f"{level_ui.hex16(movie[2])}.rgba").write_bytes(img_movie)
    else:
        (root / "images" / f"{level_ui.hex16(art[2])}.rgba").write_bytes(img_art)
        (root / "images" / f"{level_ui.hex16(font[2])}.rgba").write_bytes(img_font)
    if extra_file:
        (root / "d100" / extra_file).write_bytes(b"x")

    if log_lines is None:
        # Real logs hold many non-sampled LEVELUI rows alongside the sampled ones;
        # the unsampled dev 99 row is world-backed but not in --frames.
        log_lines = [
            decorate(f"LEVELIVE present 99 4294967295 45 abc 0 - import=0"),
            decorate(ui_line(99, "game", 3, "1111111111111111", 3, "1111111111111111", 0)),
            decorate(f"LEVELIVE present 100 4294967295 45 abc 0 - import=0"),
            decorate(ui_line(100, "game", len(gd), dig100, len(gd), "0123456789abcdef", 1)),
            decorate(ref_line(100, len(gd), "0123456789abcdef")),
            decorate(ui_line(101, menu_mode_dev101, len(md), dig101, len(md), "fedcba9876543210", 1)),
            decorate(ref_line(101, len(md), "fedcba9876543210")),
            decorate("some unrelated engine noise"),
        ]
    return "\n".join(log_lines) + "\n", str(root)


# Valid capture tests.
class PositiveTests(unittest.TestCase):
    # Both frames verify, including the menu frame samples.
    def test_positive_both_frames(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            report = level_ui.verify(log, dump, FRAMES, W, H, require_menu=True)
            self.assertTrue(report["ok"], json.dumps(report["checks"], indent=1))
            self.assertEqual(report["samples"]["100"]["mode"], "game")
            self.assertGreater(report["samples"]["100"]["changed_pixels"], 0)

    # LEVELIVE after the LEVELUI row of the same frame still counts.
    def test_same_frame_either_order(self):
        # LEVELIVE present for dev 100 after the LEVELUI 100 row: same frame, other order.
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            lines = [l for l in log.splitlines() if "LEVELIVE present 100" not in l]
            ui100 = next(i for i, l in enumerate(lines) if "LEVELUI 100" in l)
            lines.insert(ui100 + 1, decorate("LEVELIVE present 100 4294967295 45 abc 0 - import=0"))
            report = level_ui.verify("\n".join(lines) + "\n", dump, FRAMES, W, H, True)
            world = next(c for c in report["checks"] if c["id"] == "log.gameplay_world")
            self.assertTrue(world["ok"], world["detail"])

    # Unsampled LEVELUI rows (dev 99) alongside the samples are accepted.
    def test_unsampled_rows_accepted(self):
        # Non-sampled LEVELUI rows (dev 99, sample=0) sit alongside the samples.
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            order = next(c for c in report["checks"] if c["id"] == "log.frame_order")
            self.assertTrue(order["ok"], order["detail"])
            self.assertIn("99", order["detail"])

    # CLI exits 0 and writes the report on the valid case.
    def test_cli_exit_zero(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log_path = Path(tmp) / "run.log"
            log_path.write_text(log)
            out = Path(tmp) / "report.json"
            rc = level_ui.main(["--log", str(log_path), "--dump", dump,
                               "--frames", "100,101", "--size", f"{W}x{H}",
                               "--output", str(out), "--require-menu"])
            self.assertEqual(rc, 0)
            self.assertTrue(json.loads(out.read_text())["ok"])


# Invalid capture tests.
class NegativeTests(unittest.TestCase):
    # Builds a mutated case and asserts the report is not ok.
    def check_fail(self, **kw):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, **kw)
            report = level_ui.verify(log, dump, FRAMES, W, H, kw.get("require_menu", True))
            self.assertFalse(report["ok"], json.dumps(report["checks"], indent=1))
            return report

    # Shadow after foreground (digest recomputed) is still caught by
    # the receipt structure check.
    def test_rehashed_wrong_order(self):
        # shadow after foreground, but log digest recomputed -> still caught structurally
        report = self.check_fail(game_order="shadow_after")
        ids = [c["id"] for c in report["checks"] if not c["ok"]]
        self.assertTrue(any(i.startswith("frame.100.receipt") for i in ids), ids)

    # Before-alpha 254 fails the frame.100.pixels check.
    def test_wrong_alpha_before(self):
        report = self.check_fail(before_alpha=254)
        pix = next(c for c in report["checks"] if c["id"] == "frame.100.pixels")
        self.assertFalse(pix["ok"])

    # An after image not equal to the reference fails pixels.
    def test_after_not_reference(self):
        report = self.check_fail(after_eq_ref=False)
        pix = next(c for c in report["checks"] if c["id"] in ("frame.100.pixels", "frame.101.pixels"))
        self.assertFalse(pix["ok"])

    # A non-black menu before image fails frame.101.pixels.
    def test_menu_before_not_black(self):
        report = self.check_fail(menu_black=False)
        pix = next(c for c in report["checks"] if c["id"] == "frame.101.pixels")
        self.assertFalse(pix["ok"])

    # Removing all LEVELUIREF lines fails.
    def test_missing_ref(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = "\n".join(l for l in log.splitlines() if "LEVELUIREF" not in l) + "\n"
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            ids = [c["id"] for c in report["checks"] if not c["ok"]]
            self.assertIn("log.ref_pairing", ids)

    # A LEVELUIREF for dev 999 (orphan) fails.
    def test_orphan_ref(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = log.replace(decorate(ref_line(101, 4, "fedcba9876543210")),
                              decorate(ref_line(999, 4, "fedcba9876543210")))
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            self.assertFalse(report["ok"])

    # An appended LEVELUI error row fails log.no_error.
    def test_error_row(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = log + decorate("LEVELUI error stray_capture") + "\n"
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            err = next(c for c in report["checks"] if c["id"] == "log.no_error_rows")
            self.assertFalse(err["ok"])

    # A zeroed receipt digest fails frame.100.receipt.
    def test_digest_mismatch(self):
        report = self.check_fail(digest_override="0000000000000000")
        fr = next(c for c in report["checks"] if c["id"] == "frame.100.receipt")
        self.assertFalse(fr["ok"])

    # Removing all LEVELIVE lines fails.
    def test_no_levelive(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = "\n".join(l for l in log.splitlines() if "LEVELIVE" not in l) + "\n"
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            w = next(c for c in report["checks"] if c["id"] == "log.gameplay_world")
            self.assertFalse(w["ok"])

    # LEVELIVE only on frame 99 does not back game dev 100.
    def test_previous_frame_levelive_rejected(self):
        # LEVELIVE present only on the previous frame (99) must not back game dev 100.
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = "\n".join(l for l in log.splitlines() if "LEVELIVE present 100" not in l) + "\n"
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            w = next(c for c in report["checks"] if c["id"] == "log.gameplay_world")
            self.assertFalse(w["ok"])

    # A menu frame with a LEVELIVE row is rejected.
    def test_menu_with_levelive_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = log + decorate("LEVELIVE present 101 4294967295 45 abc 0 - import=0") + "\n"
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            w = next(c for c in report["checks"] if c["id"] == "log.gameplay_world")
            self.assertFalse(w["ok"])

    # A displaced shadow in a multi-pair frame fails 'immediately followed'.
    def test_displaced_shadow_rejected_in_multipair_frame(self):
        report = self.check_fail(displaced_pair=True)
        fr = next(c for c in report["checks"] if c["id"] == "frame.100.receipt")
        self.assertFalse(fr["ok"])
        self.assertIn("immediately followed", fr["detail"])

    # After and reference both at alpha 254 still fails (alpha must be 255).
    def test_after_alpha_not_255(self):
        # Both after and reference mutated identically with alpha 254: still caught.
        report = self.check_fail(after_alpha=254)
        pix = next(c for c in report["checks"] if c["id"] == "frame.100.pixels")
        self.assertFalse(pix["ok"])
        self.assertIn("after.raw alpha", pix["detail"])

    # The empty receipt digest is the FNV basis cbf29ce484222325.
    def test_empty_receipt_digest_is_fnv_basis(self):
        self.assertEqual(level_ui.hex16(level_ui.fnv1a64(b"")), "cbf29ce484222325")
        self.assertEqual(level_ui.receipt_digest(b""), "cbf29ce484222325")

    # A LEVELUI draws count of 6 vs 5 issued draws fails.
    def test_draws_must_equal_issued(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = log.replace("LEVELUI 100 game 64 48 5 ", "LEVELUI 100 game 64 48 6 ")
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            b = next(c for c in report["checks"] if c["id"] == "log.row_bounds")
            self.assertFalse(b["ok"])

    # Verifying only frame 100 fails log.sample_list.
    def test_sample_list_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            report = level_ui.verify(log, dump, [100], W, H, True)
            sl = next(c for c in report["checks"] if c["id"] == "log.sample_list")
            self.assertFalse(sl["ok"])

    # A stray.bin in the dump fails dump.inventory.
    def test_extra_file(self):
        report = self.check_fail(extra_file="stray.bin")
        inv = next(c for c in report["checks"] if c["id"] == "dump.inventory")
        self.assertFalse(inv["ok"])

    # A missing image file fails dump.images.
    def test_missing_image(self):
        report = self.check_fail(missing_image=True)
        im = next(c for c in report["checks"] if c["id"] == "dump.images")
        self.assertFalse(im["ok"])

    # Dropping the reticle draw fails log.honest_gameplay.
    def test_no_reticle(self):
        report = self.check_fail(drop_reticle=True)
        h = next(c for c in report["checks"] if c["id"] == "log.honest_gameplay")
        self.assertFalse(h["ok"])

    # A menu frame logged as game fails when a menu is required.
    def test_require_menu_missing(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, menu_mode_dev101="game")
            report = level_ui.verify(log, dump, FRAMES, W, H, require_menu=True)
            self.assertFalse(report["ok"])

    # A double space in a LEVELUI row fails the marker grammar.
    def test_malformed_row(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp)
            log = log.replace("LEVELUI 100 game", "LEVELUI 100  game")
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            g = next(c for c in report["checks"] if c["id"] == "log.marker_grammar")
            self.assertFalse(g["ok"])

    # Frames out of order (101,100) is a CLI usage error (exit 2).
    def test_cli_usage_error(self):
        rc = level_ui.main(["--log", "x", "--dump", "y", "--frames", "101,100",
                           "--size", "64x48", "--output", "z"])
        self.assertEqual(rc, 2)



class TintedGlyphRole6Tests(unittest.TestCase):
    """Role 6 TintedGlyph is a font: same-role adjacent pair, quads and shadow checks."""

    # Role constants: TintedGlyph is 6, named, and a font role.
    def test_role_constants(self):
        self.assertEqual(level_ui.ROLE_TINTEDGLYPH, 6)
        self.assertEqual(sorted(level_ui.ROLE_NAMES), [1, 2, 3, 4, 5, 6])
        self.assertEqual(level_ui.ROLE_NAMES[6], "TintedGlyph")
        self.assertIn(level_ui.ROLE_TINTEDGLYPH, level_ui.FONT_ROLES)
        self.assertNotEqual(level_ui.ROLE_TINTEDGLYPH, level_ui.ROLE_ARTWORK)

    # An adjacent tinted-glyph pair verifies.
    def test_tinted_glyph_adjacent_pair_positive(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, tinted_pair=True)
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            self.assertTrue(report["ok"], json.dumps(report["checks"], indent=1))

    # A swapped tinted-glyph pair fails frame.100.receipt.
    def test_tinted_glyph_swapped_pair_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, tinted_swapped=True)
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            self.assertFalse(report["ok"])
            fr = next(c for c in report["checks"] if c["id"] == "frame.100.receipt")
            self.assertFalse(fr["ok"])
            self.assertIn("immediately followed", fr["detail"])

    # A tinted pair across roles fails frame.100.receipt.
    def test_tinted_glyph_cross_role_pair_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, tinted_cross=True)
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            self.assertFalse(report["ok"])
            fr = next(c for c in report["checks"] if c["id"] == "frame.100.receipt")
            self.assertFalse(fr["ok"])
            self.assertIn("immediately followed", fr["detail"])

    # Role 7 (unknown) fails frame.100.receipt.
    def test_role_7_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            log, dump = build_case(tmp, role7=True)
            report = level_ui.verify(log, dump, FRAMES, W, H, True)
            self.assertFalse(report["ok"])
            fr = next(c for c in report["checks"] if c["id"] == "frame.100.receipt")
            self.assertFalse(fr["ok"])
            self.assertIn("unknown role 7", fr["detail"])

    # An Artwork shadow is rejected even with a tinted pair present.
    def test_tinted_glyph_shadow_on_non_font_rejected(self):
        # A TintedGlyph foreground with shadow=1 paired correctly is fine, but an
        # Artwork shadow must still be rejected even with role 6 present.
        draws, problems = level_ui.parse_receipt(
            draw_record(0, level_ui.ROLE_ARTWORK, 1, (0, 0, W, H), "hud\\default",
                        (8, 8, 0x1234), tri() * 2), W, H)
        self.assertTrue(any("shadow only allowed" in p for p in problems), problems)


if __name__ == "__main__":
    unittest.main()
