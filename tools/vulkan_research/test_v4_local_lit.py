"""Tests for v4_local_lit.py. Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code)"""
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np

import v4_local_lit as lit

W, H, Z = 64, 36, 10.0
PROJECTION = np.array([[0.5625, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1.001, 1], [0, 0, -0.1001, 0]], np.float32)


# Builds float32 light rows at z=8 with inverse range squared 1/36, direction +Z, cos_half 0.9, and specular 0.5.
def rows(*lights):
    out = np.zeros(len(lights), lit.LIGHT)
    for row, (x, kind, colour) in zip(out, lights):
        row["position"] = (x, 0, Z - 2)
        row["inv_range2"] = 1 / 36
        row["direction"] = (0, 0, 1)
        row["cos_half"] = 0.9
        row["color"] = (colour, colour, colour)
        row["specular"], row["kind"] = 0.5, kind
    return out


# Builds 64x36 position/albedo/color planes with normal (0,0,-1), depth 10, and optional linear color.
def planes(linear=0.2):
    position = np.zeros((H, W, 4), "<f2")
    # oct code of normal (0, 0, -1): a corner of the square; material 0, hemi 0.
    position[..., 0], position[..., 1], position[..., 2] = 1, 1, Z
    albedo = np.full((H, W, 4), 128, np.uint8)
    colour = np.full((H, W, 4), linear ** (1 / 2.2), "<f2")
    return position, albedo, colour


# Packages an identity view, the fixed projection, and supplied light rows.
def capture(*lights):
    return {"view": np.eye(4, dtype=np.float32), "projection": PROJECTION, "rows": rows(*lights)}


# Tests local-light masks, shadow classification, omni facing, and R5LT file parsing.
class LocalLit(unittest.TestCase):
    # Requires two point lights to enlarge the nonzero mask, no lights to empty it, and planted pixels to stay below mask count.
    def test_removing_a_row_shrinks_the_class(self):
        both = lit.local_lit(*planes(), capture((-6, lit.POINT, 1), (6, lit.POINT, 1)))
        one = lit.local_lit(*planes(), capture((-6, lit.POINT, 1)))
        n = int(both["mask"].sum())
        self.assertGreater(n, int(one["mask"].sum()))
        self.assertGreater(int(one["mask"].sum()), 0)
        self.assertLess(both["planted_pixels"], n)
        self.assertEqual(int(lit.local_lit(*planes(), capture())["mask"].sum()), 0)

    # Requires point/spot center coverage, a smaller spot cone, and rejection behind the light or at zero depth.
    def test_range_cone_facing_and_sky(self):
        centre = H // 2, W // 2
        self.assertTrue(lit.local_lit(*planes(), capture((0, lit.POINT, 1)))["mask"][centre])
        spot = lit.local_lit(*planes(), capture((0, lit.SPOT, 1)))["mask"]
        self.assertTrue(spot[centre])
        self.assertLess(spot.sum(), lit.local_lit(*planes(), capture((0, lit.POINT, 1)))["mask"].sum())
        self.assertFalse(spot[0, 0])
        behind = capture((0, lit.POINT, 1))
        behind["rows"]["position"][0, 2] = Z + 2
        self.assertFalse(lit.local_lit(*planes(), behind)["mask"].any())
        position, albedo, colour = planes()
        position[..., 2] = 0
        self.assertFalse(lit.local_lit(position, albedo, colour, capture((0, lit.POINT, 1)))["mask"].any())

    # Rejects 0.02 light contribution and marks dark R4 color shadowed but classified while bright color is unshadowed.
    def test_threshold_and_shadow(self):
        dim = lit.local_lit(*planes(), capture((0, lit.POINT, 0.02)))
        self.assertFalse(dim["mask"].any())
        # R4 colour far below the light's contribution: shadowed, and still in the class.
        dark = lit.local_lit(*planes(0.005), capture((0, lit.POINT, 1)))
        bright = lit.local_lit(*planes(0.9), capture((0, lit.POINT, 1)))
        self.assertTrue(dark["shadowed"][H // 2, W // 2] and dark["mask"][H // 2, W // 2])
        self.assertFalse(bright["shadowed"].any())

    # Requires OMNI_FACE center coverage only with +Z direction and accepts one SPOT row but rejects a header without rows.
    def test_omni_face_and_file(self):
        face = capture((0, lit.OMNI_FACE, 1))
        self.assertTrue(lit.local_lit(*planes(), face)["mask"][H // 2, W // 2])
        face["rows"]["direction"][0] = (0, 0, -1)
        self.assertFalse(lit.local_lit(*planes(), face)["mask"].any())
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "main.lights"
            data = b"R5LT" + struct.pack("<I", 1) + np.eye(4, dtype="<f4").tobytes() + PROJECTION.tobytes()
            path.write_bytes(data + rows((3, lit.SPOT, 0.5)).tobytes())
            got = lit.read_lights(path)
            self.assertEqual((int(got["rows"]["kind"][0]), float(got["rows"]["position"][0, 0])), (lit.SPOT, 3.0))
            path.write_bytes(data)
            with self.assertRaises(lit.v3.Bad):
                lit.read_lights(path)


if __name__ == "__main__":
    unittest.main()
