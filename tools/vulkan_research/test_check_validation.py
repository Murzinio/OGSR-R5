"""Tests of check_validation.py. Claude Sonnet 5.6 (Claude Code), Vulkan N7 worker C."""
import contextlib
import hashlib
import io
import json
import tempfile
import unittest
from pathlib import Path

import check_validation as v

NOISE = "".join(f"R5VK game validation warning: Layer name GalaxyOverlayVkLayer{s} does not conform to naming "
                "standard (Policy #LLP_LAYER_3)\n" for s in ("", "_VERBOSE", "_DEBUG"))
GOOD = ('CommandLine: ["x.exe" -renderer_r5_vk -vk_validation -vk_live]\n'
        "R5VK game validation layer VK_LAYER_KHRONOS_validation spec 1.4.363 impl 1\n" + NOISE +
        "R5VK game device ready extent=2560x1440 validation=1\n"
        "R5VK game teardown begun=5 presented=5 swapchainsDestroyed=2 validationErrors=0 validationWarnings=0\n")


# Exercises validation-log acceptance, failure reporting, and pathless CLI behavior.
class Validation(unittest.TestCase):
    # Creates a disposable run directory and registers its cleanup.
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    # Writes game.log, invokes check_validation.main, and returns its exit code plus the first JSON run report.
    def run_check(self, text):
        run = self.root / "vk"
        run.mkdir(exist_ok=True)
        (run / "game.log").write_text(text, newline="\n")
        with contextlib.redirect_stdout(io.StringIO()):
            code = v.main(["--out", str(self.root / "out.json"), str(run)])
        return code, json.loads((self.root / "out.json").read_text())["runs"][0]

    # Replaces one known-good log fragment and requires exit 1, fail status, one failure, and the expected message.
    def fails(self, old, new, message):
        self.assertIn(old, GOOD)
        code, result = self.run_check(GOOD.replace(old, new))
        self.assertEqual((code, result["pass"]), (1, False))
        self.assertEqual(len(result["failures"]), 1, result["failures"])
        self.assertIn(message, result["failures"][0])

    # Accepts the clean log with no other messages and verifies its SHA-256.
    def test_good_log(self):
        code, result = self.run_check(GOOD)
        self.assertEqual((code, result["pass"], result["other_messages"]), (0, True, []))
        self.assertEqual(result["sha256"], hashlib.sha256(GOOD.encode()).hexdigest())

    # Changes validationErrors from 0 to 1 and requires that exact failure.
    def test_errors(self):
        self.fails("validationErrors=0", "validationErrors=1", "validationErrors=1")

    # Changes validationWarnings from 0 to 2 and requires that exact failure.
    def test_warnings(self):
        self.fails("validationWarnings=0", "validationWarnings=2", "validationWarnings=2")

    # Removes the teardown marker and requires a zero-teardown failure.
    def test_no_teardown(self):
        self.fails("R5VK game teardown ", "R5VK game gone ", "got 0")

    # Adds a second teardown and requires a two-teardown failure.
    def test_two_teardowns(self):
        self.fails("R5VK game teardown ", "R5VK game teardown validationErrors=0 validationWarnings=0\n"
                   "R5VK game teardown ", "got 2")

    # Replaces the Khronos layer line and requires a layer-line failure.
    def test_layer_line_missing(self):
        self.fails("validation layer VK_LAYER_KHRONOS_validation", "validation layer none", "layer line")

    # Changes validation=1 to 0 and requires a validation=1 failure.
    def test_validation_zero(self):
        self.fails("validation=1", "validation=0", "validation=1")

    # Removes -vk_validation from the command line and requires a command-line failure.
    def test_switch_missing(self):
        self.fails(" -vk_validation", "", "command line")

    # Adds an error and a late overlay warning despite clean counters; both must appear in other_messages and fail the run.
    def test_other_messages_fail_with_clean_counts(self):
        late = NOISE.splitlines()[0]
        text = GOOD.replace("R5VK game teardown", f"R5VK game validation ERROR: bad\n{late}\nR5VK game teardown")
        code, result = self.run_check(text)
        self.assertEqual((code, result["pass"]), (1, False))
        self.assertEqual(result["other_messages"], ["R5VK game validation ERROR: bad", late])

    # Checks non-teardown validation still accepts clean input and rejects an appended validation error.
    def test_without_teardown_the_rest_still_holds(self):
        text = GOOD.replace("R5VK game teardown ", "R5VK game gone ")
        self.assertEqual(v.check_log(text, teardown=False)[0], [])
        self.assertTrue(v.check_log(text + "R5VK game validation ERROR: bad\n", teardown=False)[0])

    # Requires main to return 1 for an absent run directory.
    def test_missing_log(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(v.main([str(self.root / "absent")]), 1)


if __name__ == "__main__":
    unittest.main()
