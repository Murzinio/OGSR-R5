# Tests R4DRAW conversion for full and main-view captures, checking consumers, segments, incomplete captures, malformed blocks, and fresh-directory CLI behavior.
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

import analyze
import r4_draw


BLOCK = '''noise
* R4DRAW begin 42
* R4DRAW scope pip static 3
* R4DRAW draw 1 2 3 4 5 0
* R4DRAW draw 1 2 3 4 5 1
* R4DRAW fallback unavailable
* R4DRAW scope pip dynamic 1
* R4DRAW fallback dynamic_object
* R4DRAW scope main static 1
* R4DRAW draw 1 2 3 4 5 0
* R4DRAW scope main dynamic 0
* R4DRAW end 42 5
other noise
'''


# R4DRAW conversion tests.
class ExportTests(unittest.TestCase):
    # Main-view export of an incomplete capture returns grouping/capture.
    def test_main_view_export_and_incomplete_capture(self):
        log = ("R4DRAW begin 77 main\n"
               "R4DRAW scope main static 1\n"
               "R4DRAW draw 1 1 1 1 1 0\n"
               "R4DRAW scope main dynamic 0\n"
               "R4DRAW end 77 1\n")
        grouping, capture = r4_draw.convert(log.splitlines())
        self.assertIn('draw 0 77 1 ', grouping)
        self.assertEqual(capture['frame_id'], 77)
        self.assertEqual(capture['main']['static']['expected_submitted'], 1)
        with self.assertRaises(ValueError):
            r4_draw.convert(log.replace(' main\n', '\n', 1).splitlines())

    # Consumers and segments differ per scope in the full BLOCK.
    def test_consumers_and_segments(self):
        grouping, overlap = r4_draw.convert(BLOCK.splitlines())
        lines = [line.split() for line in grouping.splitlines()]
        self.assertEqual(lines[0], ['draw-export', '1'])
        self.assertNotEqual(lines[1][4], lines[2][4])
        self.assertNotEqual(lines[1][7], lines[2][7])
        self.assertEqual(lines[1][7], lines[5][7])
        self.assertEqual(lines[1][8:], ['5', '3', '0'])
        self.assertEqual(overlap['pairs'][0]['pip']['records'][2]['object_id'], 0)
        result = analyze.analyze(overlap)
        self.assertEqual(result['pairs'][0]['exact_multiset_matches'], 1)
        self.assertEqual(result['pairs'][1]['fallback_counts']['pip'], {'dynamic_object': 1})

    # Error begin, missing end, doubled block and scope swaps raise.
    def test_rejects_bad_blocks(self):
        cases = [
            BLOCK.replace('R4DRAW begin 42', 'R4DRAW error failed'),
            BLOCK.replace('R4DRAW end 42 5', ''),
            BLOCK + 'R4DRAW begin 43\n',
            BLOCK.replace('scope pip dynamic 1', 'scope main dynamic 1'),
            BLOCK.replace('scope pip static 3', 'scope pip static 2'),
            BLOCK.replace('end 42 5', 'end 42 4'),
            BLOCK.replace('end 42 5', 'end 43 5'),
            BLOCK.replace('fallback dynamic_object', 'draw 1 2 3 4 5 0'),
            BLOCK.replace('draw 1 2 3 4 5 0', 'draw 0 2 3 4 5 0'),
            BLOCK.replace('draw 1 2 3 4 5 0', 'draw 1 2 3 4 4294967296 0'),
            BLOCK.replace('fallback unavailable', 'fallback Bad-reason'),
            BLOCK.replace('begin 42', 'begin 42 extra'),
            BLOCK.replace('fallback unavailable', 'error broken'),
        ]
        for case in cases:
            with self.subTest(case=case), self.assertRaises(ValueError):
                r4_draw.convert(case.splitlines())

    # CLI writes a fresh output directory; invalid input exits nonzero.
    def test_cli_fresh_directory_and_invalid_input(self):
        script = Path(r4_draw.__file__)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            log = root / 'game.log'
            out = root / 'out'
            log.write_text(BLOCK, encoding='utf-8')
            command = [sys.executable, '-B', str(script), str(log), str(out)]
            self.assertEqual(subprocess.run(command, capture_output=True).returncode, 0)
            self.assertEqual(len(json.loads((out / 'overlap.json').read_text(encoding='utf-8'))['pairs']), 2)
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
            log.write_text('R4DRAW error broken\n', encoding='utf-8')
            invalid_out = root / 'invalid'
            self.assertNotEqual(subprocess.run(command[:-1] + [str(invalid_out)], capture_output=True).returncode, 0)
            self.assertFalse(invalid_out.exists())


if __name__ == '__main__':
    unittest.main()
