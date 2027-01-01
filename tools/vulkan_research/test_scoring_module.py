"""The engine's refusal against the built modules. Claude Sonnet 5.6 (Claude Code), Vulkan N7 worker D.

Set R5VK_MODULE_DIR to the folder of the built DLLs; skipped otherwise. vk_startup.h refuses a module
when GetProcAddress finds r5vkPlanted; this asks the loaded DLLs the same question.
"""
import ctypes
import os
import unittest
from pathlib import Path

FOLDER = os.environ.get("R5VK_MODULE_DIR")


# Checks built DLL export refusal when R5VK_MODULE_DIR is set.
@unittest.skipUnless(FOLDER, "R5VK_MODULE_DIR is not set")
class Exports(unittest.TestCase):
    # Loads a resolved DLL from the configured module directory with ctypes.
    def load(self, name):
        return ctypes.CDLL(str(Path(FOLDER, name).resolve()))

    # Requires GetVkGameApi and exact r5vkPlanted/r5vkPlantedScoring export presence for each module.
    def check(self, name, refused, scoring):
        module = self.load(name)
        self.assertTrue(hasattr(module, "GetVkGameApi"))
        self.assertEqual(hasattr(module, "r5vkPlanted"), refused, "engine refusal")
        self.assertEqual(hasattr(module, "r5vkPlantedScoring"), scoring)

    # Requires the release DLL to expose neither planted marker.
    def test_release(self):
        self.check("renderer_r5_vk.dll", False, False)

    # Requires the planted DLL to expose r5vkPlanted but not the scoring marker.
    def test_planted_is_refused(self):
        self.check("renderer_r5_vk_planted.dll", True, False)

    # Requires the scoring DLL to expose only r5vkPlantedScoring while its bytes still contain the launcher-refused r5vkPlanted string.
    def test_scoring_is_loaded(self):
        self.check("renderer_r5_vk_scoring.dll", False, True)
        # The launchers' text search still refuses it.
        self.assertIn(b"r5vkPlanted", Path(FOLDER, "renderer_r5_vk_scoring.dll").read_bytes())


if __name__ == "__main__":
    unittest.main()
