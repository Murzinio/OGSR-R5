"""Tests for the R5 progress page. Written by gpt-6.2-sol."""

import json
import unittest

from build import DATA, render, validate


class DashboardTests(unittest.TestCase):
    def setUp(self):
        self.data = json.loads(DATA.read_text(encoding="utf-8"))

    def test_current_data_renders_both_renderers(self):
        validate(self.data)
        page = render(self.data)
        self.assertIn("36 of 36 Cordon checks", page)
        self.assertIn("32 of 36 Cordon checks", page)
        self.assertIn("prefers-color-scheme: dark", page)

    def test_missing_nested_field(self):
        del self.data["renderers"][1]["limits"][0]["source"]
        with self.assertRaisesRegex(ValueError, "source is required"):
            validate(self.data)

    def test_shared_sources_keep_their_order(self):
        self.data["shared"]["sources"].reverse()
        with self.assertRaisesRegex(ValueError, "in this position"):
            validate(self.data)

    def test_unknown_state(self):
        self.data["renderers"][0]["phases"][0]["state"] = "passed"
        with self.assertRaisesRegex(ValueError, "state must be done or open"):
            validate(self.data)

    def test_inconsistent_totals(self):
        for key, value in (("done", 36), ("total", 40)):
            with self.subTest(key=key):
                data = json.loads(DATA.read_text(encoding="utf-8"))
                data["renderers"][1][key] = value
                with self.assertRaisesRegex(ValueError, "totals do not match phase states"):
                    validate(data)

    def test_page_escapes_text(self):
        self.data["intro"] = "<script>alert(1)</script>"
        validate(self.data)
        self.assertIn("&lt;script&gt;alert(1)&lt;/script&gt;", render(self.data))
