"""Tests for uicheck.py. Author: Claude Sonnet 5.6 (worker E)."""
import json
import tempfile
import unittest
from pathlib import Path

from PIL import Image, ImageDraw

import uicheck

H = "0123456789abcdef"


# One LEVELUI log row: device, kind, draw/issued counts and height H.
def row(dev, kind="menu", draws=3, issued=3):
    return f"[x] LEVELUI {dev} {kind} 100 100 {draws} {H} {issued} {H} 0\n"


# Writes a 100x100 shot: dark blank, or a scene with an optional white
# widget rectangle and an offset marker rectangle.
def shot(folder, name, widget=True, offset=0, blank=False):
    image = Image.new("RGB", (100, 100), (0, 0, 0) if blank else (90, 80, 70))
    draw = ImageDraw.Draw(image)
    if widget and not blank:
        draw.rectangle((70, 60, 90, 80), fill=(255, 255, 255))
    if not blank:
        draw.rectangle((10 + offset, 5, 30 + offset, 25), fill=(10, 200, 10))
    image.save(Path(folder) / f"{name}.png")


SPEC = {
    "crops": [{"name": "button", "box": [0.6, 0.5, 0.4, 0.4], "r4": ["t1"], "r5": ["t1"], "max": 0.02}],
    "moving": [{"name": "movie", "box": [0, 0, 1, 0.3], "shots": ["t1", "t2"], "min": 0.01}],
}


# Screenshot comparisons between synthetic R4 and R5 folders.
class Pixels(unittest.TestCase):
    # Builds matching t1/t2 pairs (t2 offset by 20) with per-shot overrides
    # and returns check_scenario's (failures, notes) for the pair.
    def run_case(self, **r5_args):
        with tempfile.TemporaryDirectory() as r4, tempfile.TemporaryDirectory() as r5:
            shot(r4, "t1")
            shot(r4, "t2", offset=20)
            shot(r5, "t1", **r5_args.get("first", {}))
            shot(r5, "t2", **r5_args.get("second", {"offset": 20}))
            return uicheck.check_scenario(SPEC, r4, r5)

    # Identical R4/R5 pairs pass with no failures and no notes.
    def test_match(self):
        self.assertEqual(self.run_case(), ([], []))

    # Removing the widget from R5's first shot must be reported.
    def test_missing_widget(self):
        self.assertTrue(self.run_case(first={"widget": False})[0])

    # Blank R5 substitutes for both shots must fail as blank, not match.
    def test_blank_substitute(self):
        failures = self.run_case(first={"blank": True}, second={"blank": True})[0]
        self.assertTrue(any("blank" in f for f in failures))

    # An unshifted second R5 shot (offset 0 vs 20) reads as a frozen movie.
    def test_frozen_movie(self):
        self.assertIn("movie: R5 frozen", self.run_case(second={"offset": 0})[0])


# --expect handling: a negative run must fail on the named check.
class Expect(unittest.TestCase):
    # R5 without the widget, spec naming the check: the run fails and the
    # failure names that check instead of passing as a generic mismatch.
    def test_negative_must_fail_on_the_named_check(self):
        with tempfile.TemporaryDirectory() as r4, tempfile.TemporaryDirectory() as r5:
            for folder, widget in ((r4, True), (r5, False)):
                shot(folder, "t1", widget=widget)
                shot(folder, "t2", offset=20, widget=widget)
            spec = Path(r4) / "spec.json"
            spec.write_text(json.dumps({"s": SPEC}))
            (Path(r5) / "game.log").write_text(row(1))
            args = [str(spec), "s", r4, r5, "--negative", "--expect"]
            self.assertEqual(uicheck.main(args + ["button"]), 1)
            self.assertEqual(uicheck.main(args + ["movie"]), 3)


# check_log acceptance and rejection cases.
class Log(unittest.TestCase):
    # Two rows plus LEVELUILOAD 2 with min_menu=2 is a clean log.
    def test_clean(self):
        self.assertEqual(uicheck.check_log(row(1) + row(2) + "LEVELUILOAD 2\n", expect_load=True, min_menu=2), [])

    # Empty log, issued != draws, the negative marker and a LEVELUI error
    # line are each rejected.
    def test_rejections(self):
        self.assertTrue(uicheck.check_log(""))
        self.assertTrue(uicheck.check_log(row(1, issued=2)))
        self.assertTrue(uicheck.check_log(row(1) + "R5UINEG drop=x\n"))
        self.assertTrue(uicheck.check_log(row(1) + "! LEVELUI error ui_image\n"))
        self.assertTrue(uicheck.check_log(row(1), expect_load=True))
        self.assertTrue(uicheck.check_log(row(1, draws=0, issued=0), min_menu=1))


if __name__ == "__main__":
    unittest.main()
