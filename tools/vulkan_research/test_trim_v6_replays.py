# Tests replay trimming after the last scored frame, including final-wait shortening, frame-count updates, backup creation, and refusal to lengthen or trim before the last input.
"""Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code), Vulkan N7 worker D"""
import json
import tempfile
import unittest
from pathlib import Path

import check_run
import trim_v6_replays as t

REPLAY = "fixed_dt 0.01\nsettle 3000\nwait 1000\naction torch down\nmouse_smooth 0 5 200\nwait 11000\nquit\n"


# Tests last-wait trimming, frame-count updates, backups, and refusal cases on a synthetic replay.
class Trim(unittest.TestCase):
    # Shortens the final wait to 7090 for last scored frame 800 and verifies the resulting 830-frame replay.
    def test_ends_thirty_frames_after_the_last_scored(self):
        new = t.trim(REPLAY, 800)
        self.assertEqual(new, REPLAY.replace("wait 11000", "wait 7090"))
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "a.imr"
            path.write_text(new)
            self.assertEqual(check_run.replay_frames(path), 830)

    # Leaves the replay unchanged when last scored frame 1200 would require a longer final wait.
    def test_never_lengthens(self):
        self.assertEqual(t.trim(REPLAY, 1200), REPLAY)

    # Refuses last scored frame 90 because it precedes the replay’s final input.
    def test_refuses_a_frame_before_the_last_input(self):
        with self.assertRaisesRegex(ValueError, "last input"):
            t.trim(REPLAY, 90)

    # Writes all five view replays and PLAY_FRAMES counts of 830 while preserving the original day replay as .bak-pretrim.
    def test_writes_the_replays_and_the_play_frames(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            views = check_run.PLAY_FRAMES["v6"]
            for view in views:
                (root / f"{view}.imr").write_text(REPLAY, newline="\n")
            limits = root / "limits.json"
            limits.write_text(json.dumps({"viewpoints": {v: {"frames": [700, 800]} for v in views}}))
            source = root / "check_run.py"
            source.write_bytes(Path(check_run.__file__).read_bytes())
            args = ["--views", folder, "--limits", str(limits), "--check-run", str(source), "--write"]
            self.assertEqual(t.main(args), 0)
            self.assertIn('"v6": {"day": 830, "night": 830, "sun": 830, "shots": 830, "lamp": 830}',
                          source.read_text(encoding="utf-8"))
            self.assertIn("wait 7090", (root / "day.imr").read_text())
            self.assertEqual((root / "day.imr.bak-pretrim").read_text(), REPLAY)


if __name__ == "__main__":
    unittest.main()
