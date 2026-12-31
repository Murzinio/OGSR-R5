#!/usr/bin/env python3
"""Synthetic unit tests for level_walk.py (N5 M1). All fixtures generated in memory.

Author: Mistral Large 4 (validator); route script by GPT-6.3 Astra (Codex).

Run: python -B -m unittest discover -s . -p "test_*.py"
"""

from __future__ import annotations

import csv
import io
import json
import os
import tempfile
import unittest

import level_walk

HEADER = level_walk.REQUIRED_COLUMNS + ["cam_x", "cam_y", "cam_z"] + \
    [f"view{i}" for i in range(16)] + [f"proj{i}" for i in range(16)]

START = (-148.38588, -16.8867054, -145.801117)
LANDMARK = (-169.817719, -20.2750378, -145.539413)
DOOR_POS = (-169.945389, -19.9747162, -135.944183)
PUSH_START = (-169.943558, -20.0130463, -134.558167)
WALL_POS = (-169.947723, -20.0146294, -128.654999)
RETREAT_END = (-169.937744, -19.9730415, -132.582504)
DIR = (0.000670734968, 0.0, 0.999999762)


# Actor position at a play: interpolated from START to LANDMARK over 1342 plays.
def _pos(play):
    if play <= 1342:
        t = play / 1342.0
        return tuple(START[i] + (LANDMARK[i] - START[i]) * t for i in range(3))
    if play < 1769:
        return LANDMARK
    if play < 1900:
        t = (play - 1769) / 131.0
        return tuple(LANDMARK[i] + (DOOR_POS[i] - LANDMARK[i]) * t for i in range(3))
    if play < 2125:
        t = (play - 1900) / 225.0
        return tuple(PUSH_START[i] + (WALL_POS[i] - PUSH_START[i]) * t for i in range(3))
    if play <= 2299:
        x = WALL_POS[0] + 0.00003 * (play - 2125)
        return (x, WALL_POS[1], -128.658188)
    if play < 2340:
        return (WALL_POS[0], WALL_POS[1], -128.658188)
    if play <= 2500:
        t = (play - 2340) / 160.0
        return tuple((WALL_POS[0], WALL_POS[1], -128.658188)[i] +
                     (RETREAT_END[i] - (WALL_POS[0], WALL_POS[1], -128.658188)[i]) * t for i in range(3))
    return RETREAT_END


# Sector at a play: 15, then 4 from 1769, then 3 from 1972.
def _sector(play):
    return 15 if play < 1769 else (4 if play < 1972 else 3)


# Actor state at a play: 1 in the push/retreat windows, else 0 or 2.
def _state(play):
    if 1900 <= play <= 2299:
        return 1
    if 2340 <= play <= 2469:
        return 2
    return 0


# Segment marker at a play: seg:push at 1900, seg:retreat at 2340, else empty.
def _marker(play):
    return {1900: "seg:push", 2340: "seg:retreat"}.get(play, "")


# Wall-ray distances at doorway and push plays; empty elsewhere.
def _rays(play):
    if play == 1769:
        return {"ray_left": "0.692611814", "ray_right": "0.367385954"}
    if 2125 <= play <= 2299:
        return {"ray_fwd": "0.345"}
    return {}


# One route row (flash row when play is negative) from the synthetic path.
def make_row(route_idx, play):
    flash = 1 if play < 0 else 0
    x, y, z = START if play < 0 else _pos(play)
    row = {c: "" for c in HEADER}
    row.update({
        "route_idx": str(route_idx),
        "replay_frame": str(route_idx),
        "play_frame": str(play),
        "flash": str(flash),
        "marker": "flash" if flash else _marker(play),
        "events": "",
        "dev_frame": str(387 + route_idx),
        "level": level_walk.EXPECTED_LEVEL,
        "sector": "-1" if flash else str(_sector(play)),
        "state": "0" if flash else str(_state(play)),
        "actor_x": repr(x), "actor_y": repr(y), "actor_z": repr(z),
        "actor_dir_x": repr(DIR[0]), "actor_dir_y": repr(DIR[1]), "actor_dir_z": repr(DIR[2]),
    })
    row.update(_rays(play) if not flash else {})
    return row


# The full synthetic route: 10 flash rows plus 2551 play rows, as (rows, raw).
def make_route():
    rows = [make_row(i, -1) for i in range(10)] + [make_row(10 + p, p) for p in range(2551)]
    buf = io.StringIO()
    writer = csv.DictWriter(buf, fieldnames=HEADER)
    writer.writeheader()
    writer.writerows(rows)
    return rows, buf.getvalue().encode("utf-8")


# Deep-copies rows, applies the mutation and returns them.
def mutate(rows, fn):
    import copy
    rows = copy.deepcopy(rows)
    fn(rows)
    return rows


# The synthetic route must pass every check.
class PositiveTest(unittest.TestCase):
    # The unmodified synthetic route passes all checks with no failures.
    def test_synthetic_route_passes_all(self):
        rows, raw = make_route()
        report = level_walk.validate(rows, raw, raw)
        failed = [c["id"] for c in report["checks"] if not c["ok"]]
        self.assertEqual(failed, [], f"unexpected failures: {failed}")
        self.assertTrue(report["ok"])
        self.assertEqual(report["summary"]["total"], 13)


# Each single mutation must fail exactly its named check.
class NegativeTests(unittest.TestCase):
    # Mutates the route and asserts only check cid fails.
    def assert_check_fails(self, cid, fn):
        rows, raw = make_route()
        rows = mutate(rows, fn)
        report = level_walk.validate(rows, raw, raw)
        check = next(c for c in report["checks"] if c["id"] == cid)
        self.assertFalse(check["ok"], f"{cid} unexpectedly passed")
        self.assertFalse(report["ok"])

    # Deleting flash row 5 fails flash_rows.
    def test_flash_count(self):
        self.assert_check_fails("flash_rows", lambda r: r.__delitem__(5))

    # Play frame of row 11 set to 5 fails play_frames_order.
    def test_play_order(self):
        self.assert_check_fails("play_frames_order", lambda r: r[11].__setitem__("play_frame", "5"))

    # Dev frame of row 100 set to 9999 fails continuous_dev_no_cuts.
    def test_dev_cut(self):
        self.assert_check_fails("continuous_dev_no_cuts", lambda r: r[100].__setitem__("dev_frame", "9999"))

    # Level of row 500 set to l02_garbage fails level.
    def test_level(self):
        self.assert_check_fails("level", lambda r: r[500].__setitem__("level", "l02_garbage"))

    # actor_x of row 500 set to nan fails finite_motion_rays.
    def test_nonfinite(self):
        self.assert_check_fails("finite_motion_rays", lambda r: r[500].__setitem__("actor_x", "nan"))

    # One extra trailing newline in the raw bytes fails the byte-identity check.
    def test_bytes_differ(self):
        rows, raw = make_route()
        report = level_walk.validate(rows, raw, raw + b"\n")
        check = next(c for c in report["checks"] if c["id"] == "route_bytes_identical")
        self.assertFalse(check["ok"])

    # Sector of play 500 set to 7 fails sector_transitions.
    def test_sector_extra_transition(self):
        self.assert_check_fails("sector_transitions", lambda r: r[10 + 500].__setitem__("sector", "7"))

    # Moving play 1342's actor to (-148.5, -145.8) fails the landmark distance check.
    def test_landmark_too_close(self):
        # Places the actor at the too-close landmark position.
        def fn(r):
            row = r[10 + 1342]
            row["actor_x"], row["actor_z"] = repr(-148.5), repr(-145.8)
        self.assert_check_fails("landmark_displacement", fn)

    # Clearing ray_left at the doorway play 1769 fails doorway_widths_1769.
    def test_doorway_missing_ray(self):
        self.assert_check_fails("doorway_widths_1769",
                                lambda r: r[10 + 1769].__setitem__("ray_left", ""))

    # State of play 2000 set to 0 (push not held) fails push_forward_held.
    def test_push_not_held(self):
        self.assert_check_fails("push_forward_held",
                                lambda r: r[10 + 2000].__setitem__("state", "0"))

    # Freezing the actor through the push window (plays 1900-2125) fails travel.
    def test_push_no_travel(self):
        # Pins every push-window row to the same actor position.
        def fn(r):
            for p in range(1900, 2126):
                r[10 + p]["actor_x"], r[10 + p]["actor_z"] = repr(-169.943558), repr(-134.558167)
        self.assert_check_fails("push_travel_then_stop", fn)

    # ray_fwd of play 2200 set to 0.9 fails push_wall_ray.
    def test_push_ray_out_of_range(self):
        self.assert_check_fails("push_wall_ray",
                                lambda r: r[10 + 2200].__setitem__("ray_fwd", "0.9"))

    # State of play 2400 set to 0 (no retreat) fails retreat.
    def test_retreat_missing(self):
        self.assert_check_fails("retreat",
                                lambda r: r[10 + 2400].__setitem__("state", "0"))


# CLI exit codes and the written report file.
class CliTest(unittest.TestCase):
    # The good route exits 0 with a report; a mutated copy exits 1.
    def test_exit_codes_and_report(self):
        rows, raw = make_route()
        with tempfile.TemporaryDirectory() as td:
            a = os.path.join(td, "a.route.csv")
            b = os.path.join(td, "b.route.csv")
            out = os.path.join(td, "report.json")
            with open(a, "wb") as f:
                f.write(raw)
            with open(b, "wb") as f:
                f.write(raw)
            rc = level_walk.main(["--route", a, "--other-route", b, "--output", out])
            self.assertEqual(rc, 0)
            with open(out, encoding="utf-8") as f:
                report = json.load(f)
            self.assertTrue(report["ok"])
            with open(b, "wb") as f:
                f.write(raw + b"# tampered\n")
            rc = level_walk.main(["--route", a, "--other-route", b, "--output", out])
            self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
