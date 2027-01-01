# Tests planted-tree wind evaluation on synthetic still, wind, and sunless frames, covering equal-frame acceptance, near and far mutations, and largest-square detection limits.
# Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code)
import unittest

import numpy as np

import check_v3_wind as c
import score_v3_r4 as s

H, W = 100, 300
LIMITS = {"bad_pixel": {"albedo_codes_255": 4, "depth_relative": 0.005, "normal_degrees": 3.0, "hemi_255": 4}}


# Builds a 100x300 half-float scene with position, color, and a dark right-hand sunless region.
def frame(scene=0.5):
    position = np.zeros((H, W, 4), "<f2")
    position[..., 0:3] = (0.5, 0.5, 10)
    scene_color = np.full((H, W, 4), scene, "<f2")
    scene_color[:, 200:] = 0.25  # unlit: the same with and without the sun
    return {"position": position, "color": np.full((H, W, 4), 100, "u1"), "scene_color": scene_color}


# Evaluates synthetic still, wind, and sunless frames against the planted-tree limits.
class Wind(unittest.TestCase):
    # Applies an optional wind mutation and returns the first cordon wind evaluation report.
    def evaluate(self, change=None):
        still, wind, sunless = frame(), frame(), frame(0.25)
        trees = np.zeros((H, W), bool)
        trees[:, :10] = True
        if change:
            change(wind)
        return c.evaluate(still, wind, trees, sunless, LIMITS)[0]

    # Requires identical frames to pass and both planted tree regions to be detected with a side.
    def test_equal_frames_pass_and_both_plants_are_found(self):
        report = self.evaluate()
        self.assertEqual(report["status"], "passed")
        self.assertTrue(all(v["detected"] and v["side"] for v in report["planted"].values()))

    # Rejects the far color change at opacity test 1, while the near change passes test 1 and fails test 2.
    def test_far_difference_fails_and_near_one_does_not(self):
        # Changes wind color in columns 120-139 to 200 for the far-plant case.
        def far(wind):
            wind["color"][:, 120:140] = 200

        # Changes wind color in columns 20-39 to 200 for the near-plant case.
        def near(wind):
            wind["color"][:, 20:40] = 200

        self.assertFalse(self.evaluate(far)["tests"]["1 opaque"]["pass"])
        self.assertTrue(self.evaluate(near)["tests"]["1 opaque"]["pass"])
        self.assertFalse(self.evaluate(near)["tests"]["2 opaque"]["pass"])

    # Checks square detection returns (7,5,3) at limit 200, clamps to (4,5,3) at limit 4, and reports zero for an empty mask.
    def test_largest_square(self):
        mask = np.zeros((20, 20), bool)
        mask[3:10, 5:12] = True
        self.assertEqual(c.square(mask, 200), (7, 5, 3))
        self.assertEqual(c.square(mask, 4), (4, 5, 3))
        self.assertEqual(c.square(np.zeros((4, 4), bool), 200)[0], 0)


if __name__ == "__main__":
    unittest.main()
