"""Offline checks for generic replay report and suite handling."""

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import analyze


# Offline analyze.py checks on synthetic captures with ffmpeg stubbed out.
class AnalyzeTests(unittest.TestCase):
    # The report HTML carries input/camera sections, the turn marker and its strip.
    def test_report_contains_camera_input_and_markers(self):
        rows = [
            {'t_ms': '0', 'in_dx': '0', 'in_dy': '0', 'cam_yaw': '0', 'cam_pitch': '0', 'zoom': '0'},
            {'t_ms': '100', 'in_dx': '10', 'in_dy': '0', 'cam_yaw': '0.1', 'cam_pitch': '0', 'zoom': '1'},
        ]
        captured = {
            'label': 'A',
            'rows': rows,
            'markers': [('turn', 100)],
            'flash': 0.5,
            'flash_index': 30,
            'last_frame': 2.0,
        }
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            with patch.object(analyze, 'load', return_value={**captured, 'path': out}), patch.object(analyze, 'run') as ffmpeg:
                analyze.analyze_pair(out, None, out)
            report = (out / 'report.html').read_text(encoding='utf-8')
            self.assertIn('Injected mouse counts', report)
            self.assertIn('Camera angles', report)
            self.assertIn('turn', report)
            self.assertTrue(ffmpeg.call_args.args[0][-1].endswith('strip_turn.png'))

    # load() picks run.csv, never the timing/route/bench companions; 2 flash frames found.
    def test_load_excludes_timing_route_and_historical_bench_csv(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'run.csv').write_text('t_ms,marker\n0,\n1,\n', encoding='utf-8')
            for suffix in ('timing.csv', 'route.csv', 'bench.csv'):
                (root / ('run.' + suffix)).write_text('not,a,replay,csv\n', encoding='utf-8')
            (root / 'video.mp4').touch()
            stderr = '\n'.join(
                f'frame: {index} pts: {index} pts_time:{index}.0 lavfi.signalstats.YAVG=255'
                for index in range(2)
            )
            completed = subprocess.CompletedProcess([], 0, stderr=stderr)
            with patch.object(analyze.subprocess, 'run', return_value=completed):
                result = analyze.load(root)
            self.assertEqual(result['path'], root)
            self.assertEqual(len(result['rows']), 2)

    # Suite mode pairs turn-left across A/B, links turn%20left and lists walk as A-only.
    def test_suite_links_match_reports(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ('A/turn left', 'B/turn left', 'A/walk'):
                run = root / name
                run.mkdir(parents=True)
                (run / 'video.mp4').touch()
            out = root / 'out'
            out.mkdir()
            args = ['analyze.py', str(root / 'A'), str(root / 'B'), '--out', str(out)]
            with patch.object(analyze, 'analyze_pair') as pair, patch.object(sys, 'argv', args):
                analyze.main()
            pair.assert_called_once_with(root / 'A/turn left', root / 'B/turn left', out / 'turn left')
            index = (out / 'index.html').read_text(encoding='utf-8')
            self.assertIn('turn%20left/report.html', index)
            self.assertIn('walk exists only in A', index)


if __name__ == '__main__':
    unittest.main()
