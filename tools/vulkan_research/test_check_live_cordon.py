"""N3 offline controls. GPT-6.3 Astra (Codex)."""
import struct
import unittest

from check_live_cordon import agreement, check_rows, records, level_catalog


# Builds 1,901 synthetic live records and checks stream agreement and corruption rejection.
class Live(unittest.TestCase):
    # Creates play/device frames with the sector switch at play 1769 and parses their packed log.
    @classmethod
    def setUpClass(cls):
        cls.rows = [dict(play_frame=i, dev_frame=i + 397, sector=15 if i < 1769 else 4) for i in range(1901)]
        cls.text = "\n".join(
            "CORDONLIVE play={play_frame} dev={dev_frame} sector={sector} sectors=6 traversal=984a85e85c85062e "
            "candidates=107 visible=41ea95e6e80a6596 skipped=43 progressive=9 empty=0 lod=622fe5401b353ffb "
            "draws=64 issued=6bd9b7406f454958 invalid=0".format(**r) for r in cls.rows)
        cls.frames = records(cls.text, cls.rows)

    # Requires two parses of the same 1,901-row stream to agree exactly.
    def test_exact(self):
        agreement(self.frames, records(self.text, self.rows))

    # Drops the first log row and requires an incomplete-stream ValueError.
    def test_truncation(self):
        with self.assertRaisesRegex(ValueError, "incomplete"):
            records(self.text.split("\n", 1)[1], self.rows)

    # Mutates device clock, sector, invalid count, skipped count, and play frame; each must fail its named check.
    def test_corruptions(self):
        for old, new, error in (("dev=397", "dev=398", "clock"), ("sector=4 ", "sector=15 ", "sector"),
                                ("invalid=0", "invalid=1", "invalid"), ("skipped=43", "skipped=42", "disposition"),
                                ("play=2 ", "play=1 ", "clock")):
            with self.subTest(old=old), self.assertRaisesRegex(ValueError, error):
                records(self.text.replace(old, new, 1), self.rows)

    # Zeroes dev, visible, traversal, lod, or issued at play 1769 and requires a play-1769 mismatch.
    def test_single_frame_drift(self):
        for field in ("dev", "visible", "traversal", "lod", "issued"):
            other = self.frames.copy()
            other[1769] = dict(other[1769], **{field: 0})
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "play 1769 differs"):
                agreement(other, self.frames)

    # Binds two packed rows to their issued digest, then rejects swapped ordinals, bad packing, and a missing progressive set.
    def test_packed_binding(self):
        a = (0, 3, 5, 0, 0, 32, 0, 3, 0, 3)
        b = (1, 4, 2, 0, 0, 32, 3, 3, 3, 3)
        valid = {a[1:], b[1:]}
        d = dict(draws=2, progressive=1, empty=0, issued=level_catalog.fnv1a64(struct.pack("<20I", *a, *b)))
        check_rows([a, b], d, valid, {4})
        with self.assertRaisesRegex(ValueError, "issued digest"):
            check_rows([(0, *b[1:]), (1, *a[1:])], d, valid, {4})
        with self.assertRaisesRegex(ValueError, "not a packed"):
            check_rows([a, b[:-2] + (6, 3)], d, valid, {4})
        with self.assertRaisesRegex(ValueError, "progressive count"):
            check_rows([a, b], d, valid, set())


if __name__ == "__main__":
    unittest.main()
