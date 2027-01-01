"""The second amendment: R4 entries that draw nothing are taken out of the draw counts by a measured table.
Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), Vulkan N7 worker C
"""
import json
import unittest
from pathlib import Path

import score_v5 as s
import test_score_v5_amend as amend
import test_score_v5 as base

RAW = {k: 0 if k == "glass" else 3 for k in s.KINDS}  # the fixture's R4 counts
NOTHING = {k: 1 if k in ("particles", "transparent") else 0 for k in s.KINDS}


# Tests measured R4 empty-entry tables and their interaction with lens exclusions.
class Empty(base.Score):
    lines = amend.Amendment.lines

    # Replaces the stock viewpoint’s per-frame raw/empty draw-count table in temporary limits.
    def table(self, value):
        limits = json.loads(s.LIMITS.read_text())
        limits["viewpoints"]["stock"]["r4_empty_entries"] = value
        s.LIMITS.write_text(json.dumps(limits))

    # Installs a complete raw/empty table and adjusts Vulkan particle/transparent counts with optional overrides.
    def filled(self, **vk):
        self.table({str(f): {"raw": RAW, "empty": NOTHING} for f in base.FRAMES})
        for run in ("vk", "vk-b", "control", *base.FAULTS):
            self.lines(run, **{"particles": 2, "transparent": 2, **vk})

    # Accepts Vulkan counts after measured empty R4 entries are removed from the comparison.
    def test_entries_that_draw_nothing_are_taken_out_of_r4(self):
        self.filled()
        code, report = self.run_score()
        self.assertEqual(code, 0, report["failures"] if code == 1 else report)

    # Fails when Vulkan particles are one draw below the table-adjusted expectation.
    def test_vulkan_one_draw_short_fails(self):
        self.filled(particles=1)
        self.failed("draw counts of vk differ")

    # Fails when Vulkan particles are one draw above the table-adjusted expectation.
    def test_vulkan_one_draw_too_many_fails(self):
        self.filled(particles=3)
        self.failed("draw counts of vk differ")

    # Fails raw R4 table validation before Vulkan scoring when both R4 logs exceed the measured particle count.
    def test_raw_r4_count_that_differs_from_the_table_fails(self):
        self.filled(particles=3)
        for run in ("r4-a", "r4-b"):  # one more entry on both sides: equal after the table, not the table's lists
            self.lines(run, particles=4)
        report = self.failed("raw R4 counts of r4-a differ")
        self.assertFalse(any("draw counts of" in f for f in report["failures"]), report["failures"])
        self.assertFalse(report["vulkan_scored"])

    # Refuses double subtraction when HUD or distortion is marked both as a lens entry and an empty entry.
    def test_lens_and_empty_entries_of_one_kind_are_refused(self):
        for lens, kind in (("hud_lens", "hud"), ("distort_lens", "distortion")):
            with self.subTest(kind=kind):
                self.setUp()
                self.table({str(f): {"raw": RAW, "empty": {**NOTHING, kind: 1}} for f in base.FRAMES})
                for run in ("r4-a", "r4-b", "vk", "vk-b"):
                    self.lines(run, **{lens: 1})
                code, message = self.run_score()
                self.assertEqual(code, 2, message)
                self.assertIn("taken out twice", message)

    # Refuses missing, partial, wrongly keyed, negative, or over-empty tables with the specific validation diagnostic.
    def test_an_unfilled_or_malformed_table_is_refused(self):
        row = {"raw": RAW, "empty": NOTHING}
        full = {str(f): row for f in base.FRAMES}
        first = str(base.FRAMES[0])
        for value, word in ((None, "not filled"), ({first: row}, "exactly the scored frames"),
                            ({**full, first: {"raw": RAW}}, "want 'raw' and 'empty'"),
                            ({**full, first: {"raw": RAW, "empty": {"particles": 1}}}, "want every one"),
                            ({**full, first: {"raw": RAW, "empty": {**NOTHING, "glass": 1}}}, "more empty"),
                            ({**full, first: {"raw": RAW, "empty": {**NOTHING, "hud": -1}}}, "whole numbers")):
            with self.subTest(word=word):
                self.table(value)
                code, message = self.run_score()
                self.assertEqual(code, 2, message)
                self.assertIn(word, message)

    # Requires empty-entry tables only for pond and shots and validates any table that has already been filled.
    def test_the_committed_limits_wait_for_the_measurement(self):
        views = json.loads(Path(__file__).with_name("v5_r4_limits.json").read_text())["viewpoints"]
        self.assertEqual({n for n, v in views.items() if "r4_empty_entries" in v}, {"pond", "shots"})
        for name in ("pond", "shots"):
            table = views[name]["r4_empty_entries"]
            if table is not None:  # once filled, it must be well formed
                s.r4_empty(views[name], views[name]["frames"])


for name in [n for n in vars(base.Score) if n.startswith("test_")]:
    setattr(Empty, name, None)

if __name__ == "__main__":
    unittest.main()
