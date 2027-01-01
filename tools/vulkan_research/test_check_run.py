# Author: Claude Sonnet 5.6 (claude-sonnet-5-6, Claude Code)
"""check_run.py: a good run folder of each renderer passes, each rule fails alone."""
import contextlib
import io
import tempfile
import unittest
from pathlib import Path

import check_run as c

HERE = Path(__file__).parent
RESEARCH = HERE.parent / "renderer_research"
V6_VIEWS = Path(r"D:\VKN7\V6\views")
V5_REPLAYS = {"stock": RESEARCH / "route/fixtures/cordon.imr", "torch": HERE / "v5/torch-r9.imr",
              "pond": HERE / "v5/pond-v5.imr", "fire": HERE / "v5/fire-r9.imr",
              "shots": HERE / "v5/shots-r9.imr", "sun": HERE / "v5/sun.imr"}
FAIL = ("x R5VK collect validate result=FAIL dev=28 play=4294967295 token=display_middle_gray view=0 "
        "section=9 ordinal=-1 fatal=1")
FRAMES = 20
# Real runs on the machine that found the defect; skipped elsewhere.
BAD = Path("D:/VKN7/o/framediag-npc/shots-vk")
GOOD = Path("D:/VKN7/o/framediag/shots-vk")
RELOAD = Path("D:/VKN7/o/v5r-precache/reload9-vk")
HUNG = Path("D:/VKN7/o/v5r-tip/interactive")


UPLOAD_ON = "x R5VK light image upload verify=on"
VALIDATION = ["x R5VK game validation layer VK_LAYER_KHRONOS_validation spec 1 impl 1",
              "x R5VK game device ready extent=1x1 validation=1",
              "x R5VK game teardown begun=1 validationErrors=0 validationWarnings=0",
              UPLOAD_ON]
# Builds synthetic R4/Vulkan logs with validation, presentation, capture, and replay-completion records for 20 play frames.
def log(vk, frames=FRAMES, captured=(5,)):
    lines = ["x CommandLine: [a.exe -renderer_r5_vk -vk_validation -vk_collect]" if vk
             else "x CommandLine: [a.exe -r4_reference_pose]"]
    if vk:
        lines += VALIDATION
    if vk:
        lines += ["x R5VK collect validate result=PASS dev=28 play=4294967295", "x R5VK world presented"]
        lines += ["x R5VK collect preplay submitted=1 dropped=0 tokens=0"]
        lines += ["x R5VK world presented"] * frames
        lines += [f"x R5VK collect capture play={f} dropped_sections=0x0" for f in captured]
    else:
        lines += [f"x R4DUMP display play={f} rain=0" for f in captured]
    return lines + [f"x immersion_replay: done frames={frames + c.FLASH_FRAMES} csv=a.csv"]


def reload_log(views=3):
    """Two save loads of one level: the reload cuts the replay and three preview views follow."""
    loaded = "x * Game test is successfully loaded from file 'test.sav'"
    view = "x R5VK collect preplay view dev=1"
    lines = log(True)
    lines[1:1] = [loaded, "x R5VK collect level_Load level=l01 frame=12", view]
    return lines + ["x R5VK world presented", loaded] + [view, "x R5VK world presented"] * views + [
        "x TEST reload: 3 frames after the reload, quit"]


# Checks run-folder acceptance and each independent refusal rule, including optional recorded-run integrations.
class Check(unittest.TestCase):
    # Writes game.log and optional exit.txt/frames.tsv in a disposable run folder registered for cleanup.
    def run_folder(self, lines, exit_code="0", tsv=None):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        run = Path(tmp.name)
        (run / "game.log").write_text("\n".join(lines) + "\n")
        if exit_code is not None:
            (run / "exit.txt").write_text(exit_code + "\n")
        if tsv is not None:
            (run / "frames.tsv").write_text(tsv)
        return run

    # Requires c.check to raise Refused matching the supplied message fragment.
    def refused(self, part, lines, **kw):
        with self.assertRaisesRegex(c.Refused, part):
            c.check(self.run_folder(lines, **kw), FRAMES, (5,))

    # Requires validation error/warning counts, teardown, layer line, validation flag, and command-switch mutations to fail.
    def test_validation_layer(self):
        for old, new, part in (("validationErrors=0", "validationErrors=1", "validationErrors=1"),
                               ("validationWarnings=0", "validationWarnings=2", "validationWarnings=2"),
                               ("R5VK game teardown ", "R5VK game gone ", "got 0"),
                               ("validation layer VK_LAYER_KHRONOS_validation", "validation layer none", "layer line"),
                               ("validation=1", "validation=0", "validation=1"),
                               (" -vk_validation", "", "command line")):
            with self.subTest(part):
                lines = [x.replace(old, new) for x in log(True)]
                self.assertNotEqual(lines, log(True))
                self.refused(part, lines)

    # Allows an explicitly validation-off run to pass, but still rejects validationErrors=1 when the layer ran.
    def test_a_run_allowed_without_validation(self):
        off = [x.replace(" -vk_validation", "").replace("validation=1", "validation=0")
               for x in log(True) if x != VALIDATION[0]] + ["x Test switches count=0"]
        run = self.run_folder(off)
        self.assertEqual(c.check(run, FRAMES, (5,), off_allowed=True), "vk")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(c.main(["--frames", str(FRAMES), "--validation-off-allowed", str(run)]), 0)
        self.assertIn("(validation off)", out.getvalue())
        # Allowed to run without it, but it ran with it: still held to 0/0.
        bad = [x.replace("validationErrors=0", "validationErrors=1") for x in log(True)]
        with self.assertRaisesRegex(c.Refused, "validationErrors=1"):
            c.check(self.run_folder(bad), FRAMES, (5,), off_allowed=True)

    # Accepts equivalent good R4 and Vulkan folders and returns the detected renderer.
    def test_good(self):
        for vk in (True, False):
            run = self.run_folder(log(vk))
            self.assertEqual(c.check(run, FRAMES, (5,)), "vk" if vk else "r4")

    # Exercises fail/fatal/exit/replay/capture/command/preplay/presentation refusals independently on both renderers.
    def test_each_rule(self):
        for vk in (True, False):
            self.refused("result=FAIL", log(vk) + [FAIL.replace("fatal=1", "fatal=0")])
            self.refused("fatal=1", log(vk) + ["x R5VK something fatal=1"])
            self.refused("exit code", log(vk), exit_code="3")
            self.refused("replay end", log(vk)[:-1])
            self.refused("replay end", log(vk, frames=FRAMES - 1))
            self.refused("scored play 5", log(vk, captured=()))
        self.refused("CommandLine", log(True)[1:])
        self.refused("result=PASS", [x for x in log(True) if "PASS" not in x])
        self.refused("preplay submitted", [x for x in log(True) if "preplay" not in x])
        short = log(True)
        short.remove("x R5VK world presented")
        self.refused(f"{FRAMES - 1} play frames were presented", short)

    # Requires frame-log-off not to substitute for the required per-play world presentations.
    def test_frame_log_off_is_not_a_run(self):
        lines = [line for line in log(True) if line != "x R5VK world presented"]
        self.refused("play frames were presented", lines + ["x R5VK frame log off",
                                                           "x R5VK world first presented generation=1 serial=1"])

    # Requires upload verification to be on for placed V6 runs and rejects verify=off even when placement markers differ.
    def test_upload_check_off_is_not_a_run(self):
        placed = "x N7PLACE applied"
        missing = [x for x in log(True) if x != UPLOAD_ON] + [placed]
        off = "x R5VK light image upload verify=off"
        self.assertEqual(c.check(self.run_folder(log(True) + [placed]), FRAMES, (5,), placed=True), "vk")
        for lines, part in ((log(True) + [placed, off], "check was off"), (missing + [off], "check was off"),
                            (missing, "without an 'upload verify=on' line")):
            with self.assertRaisesRegex(c.Refused, part):
                c.check(self.run_folder(lines), FRAMES, (5,), placed=True)
        # Not a V6 view: the marker may be missing, "off" is still refused. R4 logs none.
        self.assertEqual(c.check(self.run_folder(missing), FRAMES, (5,)), "vk")
        self.refused("check was off", log(True) + [off])
        self.assertEqual(c.check(self.run_folder(log(False) + [placed]), FRAMES, (5,), placed=True), "r4")
        self.refused("check was off", log(False) + [off])

    # Requires exactly one N7PLACE applied line for placed runs while unplaced V3/V5 runs remain exempt.
    def test_v6_view_needs_one_placement_line(self):
        line = "x N7PLACE applied"
        for vk in (True, False):
            for count in (0, 1, 2):
                run = self.run_folder(log(vk) + [line] * count)
                if count == 1:
                    self.assertEqual(c.check(run, FRAMES, (5,), placed=True), "vk" if vk else "r4")
                else:
                    with self.assertRaisesRegex(c.Refused, f"N7PLACE applied' line, the log has {count}"):
                        c.check(run, FRAMES, (5,), placed=True)
                c.check(run, FRAMES, (5,))  # V3 and V5 runs are not asked for it

    # Uses the replay path's V6/views parent to require placement proof and returns the expected CLI status for zero, one, or two markers.
    def test_the_replay_path_names_a_v6_view(self):
        # The command line the launchers use: --replay decides, there is no flag.
        with tempfile.TemporaryDirectory() as tmp:
            for folder, want in (("V6/views", 2), ("v5", 0)):
                replay = Path(tmp) / folder / "day.imr"
                replay.parent.mkdir(parents=True)
                replay.write_text(f"fixed_dt 0.01\nwait {(FRAMES - 1) * 10}\n")
                for count, status in ((0, want), (1, 0), (2, want)):
                    run = self.run_folder(log(False) + ["x Test switches count=0"] + ["x N7PLACE applied"] * count)
                    with contextlib.redirect_stdout(io.StringIO()):
                        self.assertEqual(c.main(["--replay", str(replay), str(run)]), status, (folder, count))

    # Rejects g_actor_shadow on in log or run.ltx while accepting an explicit off setting.
    def test_actor_shadow(self):
        for vk in (True, False):
            for line in ("~ g_actor_shadow on", "- g_actor_shadow on", "x g_actor_shadow 1"):
                self.refused("game.log has g_actor_shadow on", log(vk) + [line])
            run = self.run_folder(log(vk) + ["- g_actor_shadow off"])
            (run / "run.ltx").write_text("g_3d_pda on\ng_actor_shadow off\ng_always_run on\n")
            c.check(run, FRAMES, (5,))
            (run / "run.ltx").write_text("g_actor_shadow on\n")
            with self.assertRaisesRegex(c.Refused, "run.ltx has g_actor_shadow on"):
                c.check(run, FRAMES, (5,))

    # Accepts only the known incomplete_selection 0 of 3 UI line and rejects other UI errors and malformed known lines.
    def test_ui_errors(self):
        for vk in (True, False):
            run = self.run_folder(log(vk) + ["[27.12.26 01:00:00.000] [1] " + c.KNOWN_UI_LINE])
            c.check(run, FRAMES, (5,))
            for line in ("LEVELUI error ui_shader", "LEVELUI error incomplete_selection 1 of 3",
                         c.KNOWN_UI_LINE + "0", c.KNOWN_UI_LINE + " x", "LEVELUI error movie_stage name=a"):
                self.refused("LEVELUI error", log(vk) + ["x " + c.KNOWN_UI_LINE, "x " + line])

    # Requires camera rows for frames-1 and noise rows for frames when noise is present, rejecting shortages.
    def test_frames_tsv(self):
        # Builds tab-separated camera and noise rows for the supplied play-frame ranges.
        def tsv(camera, noise=()):
            return "".join(f"camera\t{p}\t0\n" for p in camera) + "".join(f"noise\t{p}\t0\n" for p in noise)
        c.check(self.run_folder(log(True), tsv=tsv(range(FRAMES - 1))), FRAMES)
        c.check(self.run_folder(log(True), tsv=tsv(range(FRAMES - 1), range(-5, FRAMES))), FRAMES)
        self.refused("lack a camera line", log(True), tsv=tsv(range(FRAMES - 2)))
        self.refused("lack a noise line", log(True), tsv=tsv(range(FRAMES - 1), range(FRAMES - 1)))

    # Checks expected switch values, rejects unexpected/missing switches, and allows diagnostic switches only with frames.tsv.
    def test_switches(self):
        # Appends a switch count and one Test switch row per supplied setting.
        def switched(vk, **switches):
            return log(vk) + [f"x Test switches count={len(switches)}"] + [f"x Test switch {k}={v}" for k, v in switches.items()]

        # Calls c.check with the expected switch mapping and optional run arguments.
        def accept(lines, expected, **kw):
            c.check(self.run_folder(lines, **kw), FRAMES, switches=expected)

        # Requires the accepted-switch helper to raise Refused with the expected fragment.
        def refused(part, lines, expected, **kw):
            with self.assertRaisesRegex(c.Refused, part):
                accept(lines, expected, **kw)
        grass = {"OGSR_VK_NO_GRASS": "1"}
        accept(switched(True, OGSR_VK_WORLD_CAPTURE="d:\\m", OGSR_VK_OUTPUT="d:\\ui", **grass), grass)
        accept(switched(False), {})
        refused("want '1', the log has 'none'", switched(True), grass)
        refused("want '1', the log has '2'", switched(True, OGSR_VK_NO_GRASS="2"), grass)
        refused("unexpected switch OGSR_VK_NO_GRASS", switched(True, **grass), {})
        refused("unexpected switch OGSR_VK_WORLD_CAPTURE", switched(False, OGSR_VK_WORLD_CAPTURE="m"), {})
        refused("does not list", log(True), {})
        refused("unexpected switch OGSR_DIAG_FRAMELOG", switched(True, OGSR_DIAG_FRAMELOG="f"), {})
        tsv = "".join(f"camera\t{p}\t0\n" for p in range(FRAMES))
        accept(switched(True, OGSR_DIAG_FRAMELOG="f", OGSR_DIAG_NO_G="1"), {}, tsv=tsv)
        refused("unexpected switch OGSR_VK_NO_GRASS", switched(True, **grass), {}, tsv=tsv)
        refused("OGSR_DIAG_NO_G", switched(True), {"OGSR_DIAG_NO_G": "1"}, tsv=tsv)
        run = self.run_folder(switched(True, **grass))
        self.assertEqual(c.main(["--frames", str(FRAMES), "--expect-switch", "OGSR_VK_NO_GRASS=1", str(run)]), 0)
        self.assertEqual(c.main(["--frames", str(FRAMES), str(run)]), 2)

    # Accepts two planned loads with three preview views only when loads=2, and rejects wrong load/quit/view/first-pass/presentation/fail variants.
    def test_planned_reload(self):
        c.check(self.run_folder(reload_log()), FRAMES, (5,), loads=2)
        with self.assertRaisesRegex(c.Refused, "were presented"):  # the default stays strict
            c.check(self.run_folder(reload_log()), FRAMES, (5,))

        # Requires planned-reload check to raise Refused for the supplied mutation and load count.
        def refused(part, lines, loads=2):
            with self.assertRaisesRegex(c.Refused, part):
                c.check(self.run_folder(lines), FRAMES, (5,), loads=loads)
        refused("save loads", reload_log(), loads=3)
        refused("quit", reload_log()[:-1])
        refused("preview views after", reload_log(views=2))
        refused("load 2 has no preplay view", reload_log(views=0))
        refused("first-pass", [x.replace("play=4294967295", "play=7") for x in reload_log()])
        short = reload_log()
        short.remove("x R5VK world presented")
        refused("were presented", short)
        refused("result=FAIL", reload_log() + [FAIL])

    # When recorded folders exist, accepts the reload with recorded switches and rejects missing switches, defaults, and the hung replay.
    @unittest.skipUnless(RELOAD.is_dir() and HUNG.is_dir(), "the recorded runs are not on this machine")
    def test_the_recorded_reload_runs(self):
        recorded = {"OGSR_VK_NO_GRASS": "1", "OGSR_VK_RELOAD_AT": "400"}
        self.assertEqual(c.check(RELOAD, 402, (250,), loads=2, switches=recorded, off_allowed=True), "vk")
        with self.assertRaisesRegex(c.Refused, "unexpected switch"):
            c.check(RELOAD, 402, (250,), loads=2, switches={})
        with self.assertRaises(c.Refused):
            c.check(RELOAD, 402, (250,))
        with self.assertRaisesRegex(c.Refused, "replay end"):
            c.check(HUNG, 402, loads=2)

    # Requires rain, wetness, and thunderbolt to be zero on scored R4 frames only when dry=True, and requires captured frames.
    def test_dry_weather_of_the_scored_frames(self):
        # Builds an R4 folder whose scored display row carries the supplied weather record.
        def r4(record):
            return self.run_folder([l if "R4DUMP display" not in l else f"x R4DUMP display play=5 {record}"
                                    for l in log(False)])
        dry = "rain=0 wetness=0 dof=0,0,0,0 lamp_flares=0 thunderbolt=0"
        c.check(r4(dry), FRAMES, (5,), dry=True)
        for name in ("rain", "wetness", "thunderbolt"):
            wet = r4(dry.replace(f"{name}=0", f"{name}=1"))
            c.check(wet, FRAMES, (5,))  # without the flag the values are not read
            with self.assertRaisesRegex(c.Refused, f"{name}=1, want 0"):
                c.check(wet, FRAMES, (5,), dry=True)
        with self.assertRaisesRegex(c.Refused, "no thunderbolt value"):
            c.check(r4("rain=0 wetness=0"), FRAMES, (5,), dry=True)
        with self.assertRaisesRegex(c.Refused, "needs the scored frames"):
            c.check(r4(dry), FRAMES, dry=True)

    # Requires every planted FAIL row to carry display_middle_gray and rejects other tokens or a missing refusal.
    def test_planted_refusal_names_its_token(self):
        layer = VALIDATION[:2]  # no teardown after a refusal
        planted = self.run_folder(log(True)[:1] + layer + [FAIL], exit_code="3")
        c.check(planted, FRAMES, expect_token="display_middle_gray")
        for token in ("display_middle", "late_bones"):
            with self.assertRaisesRegex(c.Refused, "other refusal"):
                c.check(planted, FRAMES, expect_token=token)
        with self.assertRaisesRegex(c.Refused, "did not happen"):
            c.check(self.run_folder(log(True)), FRAMES, expect_token="late_bones")

    # Requires planted refusals to retain a valid layer line and clean validation messages.
    def test_planted_refusal_keeps_the_layer_clean(self):
        for lines, part in ((log(True)[:1], "layer line"),
                            (log(True)[:1] + VALIDATION[:2] + ["x R5VK game validation error: bad"], "message")):
            with self.assertRaisesRegex(c.Refused, part):
                c.check(self.run_folder(lines + [FAIL], exit_code="3"), FRAMES, expect_token="display_middle_gray")

    # When V5 replays exist, requires replay_frames for all six views to equal PLAY_FRAMES['v5'].
    @unittest.skipUnless(all(p.is_file() for p in V5_REPLAYS.values()), "this branch has no V5 replays")
    def test_the_scorer_counts_are_the_replays(self):
        self.assertEqual({k: c.replay_frames(p) for k, p in V5_REPLAYS.items()}, c.PLAY_FRAMES["v5"])

    # When V6 views exist, requires replay_frames for every V6 view to equal PLAY_FRAMES['v6'].
    @unittest.skipUnless(V6_VIEWS.is_dir(), "the V6 replays are not on this machine")
    def test_the_v6_counts_are_the_replays(self):
        self.assertEqual({k: c.replay_frames(V6_VIEWS / f"{k}.imr") for k in c.PLAY_FRAMES["v6"]},
                         c.PLAY_FRAMES["v6"])

    # When recorded good/bad folders exist, accepts the good run with validation off and rejects the bad token display_middle_gray.
    @unittest.skipUnless(BAD.is_dir() and GOOD.is_dir(), "the recorded runs are not on this machine")
    def test_the_recorded_runs(self):
        frames = c.replay_frames(HERE / "v5/shots-v5.imr")
        self.assertEqual(c.check(GOOD, frames, off_allowed=True), "vk")  # recorded without the layer
        with self.assertRaisesRegex(c.Refused, "token=display_middle_gray"):
            c.check(BAD, frames)


if __name__ == "__main__":
    unittest.main()
