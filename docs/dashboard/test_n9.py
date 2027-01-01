"""Tests for the N9 tracker page. Written by claude-sonnet-5-6."""

import json
import unittest

from n9 import DATA, difference, render, validate


def cell(fps, p95, low1):
    return {"fps": fps, "p95": p95, "low1": low1}


class TrackerTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(DATA.read_text(encoding="utf-8"))
        self.task = self.data["steps"][0]["tasks"][0]

    def test_current_data_renders(self):
        validate(self.data)
        self.assertIn("prefers-color-scheme: dark", render(self.data))

    def test_validation_errors(self):
        for change, message in (({"state": "passed"}, "state is 'passed'"),
                                ({"link": "htp://x"}, "HTTPS URL"),
                                ({"state": "dropped"}, "note is required"),
                                ({"nots": "x"}, "unknown fields: nots")):
            with self.subTest(change=change):
                self.setUp()
                self.task.update(change)
                with self.assertRaisesRegex(ValueError, message):
                    validate(self.data)

    def test_missing_and_bad_cells(self):
        row = self.data["results"]["rows"][0]
        del row["r4"]
        with self.assertRaisesRegex(ValueError, "r4 is required"):
            validate(self.data)
        row["r4"] = cell(100, float("nan"), 80)
        with self.assertRaisesRegex(ValueError, "p95 must be a number"):
            validate(self.data)

    def test_percent_both_directions(self):
        # fps: less is worse. p95: more is worse. Exactly 10 % still counts.
        self.assertEqual(difference(100, 90, False), (-10.0, True))
        self.assertEqual(difference(100, 89.9, False)[1], False)
        self.assertEqual(difference(100, 130, False), (30.0, True))
        self.assertEqual(difference(9.7, 10.67, True), (10.0, True))
        self.assertEqual(difference(9.7, 10.68, True)[1], False)
        self.assertEqual(difference(10, 7, True), (-30.0, True))

    def test_null_cells(self):
        self.data["results"]["rows"] = [
            {"test": "T", "preset": "P", "r4": cell(100, 10, 80), "start": None, "current": None}]
        page = render(self.data)
        self.assertEqual(page.count("<td>not measured</td>"), 9)
        self.assertNotIn("reached</span>", page)

    def test_page_escapes_text(self):
        self.task["note"] = self.data["now"] = "<script>alert(1)</script>"
        validate(self.data)
        page = render(self.data)
        self.assertNotIn("<script>", page)
        self.assertIn("&lt;script&gt;", page)


if __name__ == "__main__":
    unittest.main()
