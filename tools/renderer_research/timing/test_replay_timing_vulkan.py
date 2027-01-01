# The Vulkan copy of test_replay_timing.py; column names adjusted to the combined reader by claude-sonnet-5-6.
# Quoted-header regression added by claude-sonnet-5-6.
"""Vulkan measured-timing fixtures ported from DX12 commit 772e239b2.

Only modules present in this checkout are exercised.  The original producer
credit is Murzinio, e91e35512 (AI-Model: muse-wonder-1.0).
"""
import csv
from datetime import datetime, timedelta, timezone
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))

import legacy
import overhead
import replay_timing
import series
import stationary
import sun_pairs


# Builds aligned Vulkan timing/replay rows with flash, segment, zoom and z/pip fields.
def _rows_for_run(count, segment_at=None, segment_name='', segment_length=0,
                  zoomed_at=None, actions_at=None):
    timing = []
    replay = []
    markers = []
    flashes = []
    play = 0
    for index in range(count):
        flash = index < 3
        in_segment = (segment_at is not None and
                      segment_at <= index < segment_at + segment_length)
        marker = 'flash' if flash else ''
        if in_segment and index == segment_at:
            marker = 'seg:' + segment_name
        if segment_at is not None and index == segment_at + segment_length:
            marker = 'seg_end'
        zoomed = bool(zoomed_at and zoomed_at(index))
        actions = actions_at(index) if actions_at else ''
        if marker and marker != 'flash':
            markers.append((marker, index))
        if flash:
            flashes.append(index)
        timing.append({
            'engine_frame': str(1000 + index), 'replay_frame': str(index),
            'play_frame': '-1' if flash else str(play),
            'frame_ms': str(10.0 + (index % 5) * 0.25),
            'seg_name': segment_name if in_segment else '', 'marker': marker,
            'flash': '1' if flash else '0', 'zoomed': '1' if zoomed else '0',
            'last_sample': '1' if index == count - 1 else '0',
        })
        replay.append({
            'frame': str(index), 't_ms': str(index * 10.0), 'dt': '0.01',
            'zoom': '1' if zoomed else '0', 'z': '0', 'pip': '0',
            'in_dx': '0', 'in_dy': '0', 'cam_yaw': '0', 'cam_pitch': '0',
            'actions': actions, 'marker': marker,
        })
        if not flash:
            play += 1
    return timing, replay, markers, flashes


# Builds the 656-row still fixture: three flashes, 250 played rows, a 400-row still segment and completion records.
def stationary_fixture():
    # Three flash rows and 250 played rows precede the 400-row still span.
    timing, replay, markers, flashes = _rows_for_run(
        3 + 250 + 400 + 1 + 2, segment_at=253, segment_name='still',
        segment_length=400, zoomed_at=lambda index: 253 <= index < 653,
    )
    lines = ['immersion_replay: start c:\\test.imr csv=c:\\replay.csv']
    lines += [f'immersion_replay: flash frame={frame}' for frame in flashes]
    lines += [f'immersion_replay: marker {label} frame={frame}' for label, frame in markers]
    lines.insert(4, 'R4ALIGN start 1253')
    lines += ['immersion_timing_pacing: present_samples=656 max_fps_lock=0 vsync_frames=0 vulkan_frames=0',
              'immersion_timing: done frames=656 csv=c:\\replay.timing.csv',
              'immersion_replay: done frames=656 csv=c:\\replay.csv']
    return lines, timing, replay


# Writes timing CSV, replay CSV and game.log for a synthetic run and returns their paths.
def write_fixture(root, stem, lines, timing, replay):
    root = Path(root)
    timing_path = root / f'{stem}.timing.csv'
    replay_path = root / f'{stem}.csv'
    log_path = root / 'game.log'
    with timing_path.open('w', encoding='utf-8', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=replay_timing.TIMING_COLUMNS)
        writer.writeheader()
        writer.writerows(timing)
    with replay_path.open('w', encoding='utf-8', newline='') as stream:
        writer = csv.DictWriter(stream, fieldnames=replay_timing.VULKAN_REPLAY_COLUMNS)
        writer.writeheader()
        writer.writerows(replay)
    log_path.write_text('\n'.join(lines), encoding='utf-8')
    return log_path, timing_path, replay_path


# Hashes synthetic Vulkan archive files for metadata identity checks.
def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


# Exercise Vulkan measured replay loading, validation and downstream archive readers.
class ReplayTimingTests(unittest.TestCase):
    # Requires exactly one valid pacing record for fresh runs, rejects FPS/VSync/count/backend faults, and checks historical opt-in.
    def test_pacing_evidence_is_required_for_fresh_runs(self):
        lines, timing, replay = stationary_fixture()
        proof = "immersion_timing_pacing: present_samples=656 max_fps_lock=0 vsync_frames=0 vulkan_frames=0"
        self.assertEqual(replay_timing.parse_log_lines(lines)["pacing"]["present_samples"], 656)
        for replacement, message in (
            ("", "missing frame pacing evidence"),
            (proof.replace("max_fps_lock=0", "max_fps_lock=60"), "FPS lock active"),
            (proof.replace("vsync_frames=0", "vsync_frames=1"), "VSync active"),
            (proof.replace("present_samples=656", "present_samples=655"), "sample count"),
            (proof.replace("vulkan_frames=0", "vulkan_frames=1"), "backend counts"),
            (proof.replace("max_fps_lock=0", "max_fps_lock=off"), "malformed"),
        ):
            with self.subTest(replacement=replacement), self.assertRaisesRegex(ValueError, message):
                replay_timing.parse_log_lines([line.replace(proof, replacement) for line in lines])

        historical = [line.replace(proof, "") for line in lines]
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(Path(directory), "replay", historical, timing, replay)
            with self.assertRaisesRegex(ValueError, "missing frame pacing evidence"):
                replay_timing.load_run(log, timing_path, replay_path)
            run = replay_timing.load_run(log, timing_path, replay_path, allow_historical=True)
            self.assertIsNone(run["log"]["pacing"])
            with self.assertRaisesRegex(ValueError, "row counts"):
                replay_timing.validate_records(historical, timing[:-1], replay,
                                               timing_path, replay_path, allow_historical=True)

        with self.assertRaisesRegex(ValueError, "exactly one immersion_timing_pacing"):
            replay_timing.parse_log_lines([proof, *lines])
        with self.assertRaisesRegex(ValueError, "pacing evidence outside"):
            replay_timing.parse_log_lines([proof, *historical])
        capped = [line.replace("max_fps_lock=0", "max_fps_lock=60") for line in lines]
        with self.assertRaisesRegex(ValueError, "FPS lock active"):
            replay_timing.parse_log_lines(capped, allow_historical=True)

    # Requires an initial mailbox present mode and rejects missing, FIFO-capped or mid-run mode changes.
    def test_native_vulkan_requires_actual_swapchain_modes(self):
        base, *_ = stationary_fixture()
        lines = [line.replace("vulkan_frames=0", "vulkan_frames=656") for line in base]
        mailbox = ("R5VK game vkwsi: swapchain 1280x720 VK_FORMAT_B8G8R8A8_UNORM "
                   "VK_PRESENT_MODE_MAILBOX_KHR images=3 retired=0")
        fifo = mailbox.replace("MAILBOX", "FIFO")
        timing_index = next(i for i, line in enumerate(lines) if "immersion_timing: done" in line)
        self.assertEqual(replay_timing.parse_log_lines([mailbox, *lines])["pacing"]["vulkan_modes"],
                         ["VK_PRESENT_MODE_MAILBOX_KHR"])
        for capture, message in (
            (lines, "missing initial Vulkan present mode"),
            ([fifo, *lines], "capped or unknown"),
            ([mailbox, *lines[:timing_index], fifo, *lines[timing_index:]], "capped or unknown"),
        ):
            with self.subTest(message=message), self.assertRaisesRegex(ValueError, message):
                replay_timing.parse_log_lines(capture)

    # Checks Vulkan z/pip columns, 400/256 stationary counts, start frame 253, matched times and segment-width rejection.
    def test_stationary_measured_fixture_and_vulkan_columns(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            run = replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            self.assertIsNone(run['log']['reference_dev_frame'])
            self.assertEqual(tuple(run['replay_rows'][0]), replay_timing.VULKAN_REPLAY_COLUMNS)
            self.assertTrue(all(row['z'] == '0' and row['pip'] == '0' for row in run['replay_rows']))
            self.assertTrue(any(row['zoomed'] == '1' for row in run['timing_rows']))
            report = stationary.validate(
                lines, run['timing_rows'], 'control', timing_path.resolve(),
                replay_rows=run['replay_rows'], replay_path=replay_path.resolve(),
            )
            self.assertEqual(report['counted'], 400)
            self.assertEqual(report['matched_frame_ms']['count'], 256)
            self.assertEqual(report['start_replay_frame'], 253)
            self.assertTrue(report['historical_exclusions'])
            self.assertEqual(len(replay_timing.stationary_times(run, matched=True)), 256)
            for width in (399, 401):
                with self.assertRaises(ValueError):
                    replay_timing.segment_rows(run, ('seg:still', 'seg_end'), width)

    # Runs stationary.py on the measured fixture, then requires failure when the replay CSV is removed.
    def test_stationary_cli_measured(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            command = [sys.executable, '-B', str(Path(stationary.__file__)),
                       str(log), str(timing_path), '--mode', 'control']
            result = subprocess.run(command, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(json.loads(result.stdout)['counted'], 400)
            replay_path.unlink()
            result = subprocess.run(command, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertFalse(json.loads(result.stdout)['qualified'])

    # Quoted header names select the same layout as bare ones, and keep each layout's extra-column rule.
    def test_quoted_replay_header_selects_layout(self):
        _, _, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'replay.csv'
            for columns, extra_allowed in ((replay_timing.VULKAN_REPLAY_COLUMNS, True),
                                           (replay_timing.REPLAY_COLUMNS, False)):
                with self.subTest(columns=len(columns)):
                    rows = [{name: row[name] for name in columns} for row in replay]
                    with path.open('w', encoding='utf-8-sig', newline='') as stream:
                        writer = csv.DictWriter(stream, fieldnames=columns, quoting=csv.QUOTE_ALL)
                        writer.writeheader()
                        writer.writerows(rows)
                    self.assertEqual(replay_timing.read_replay_csv(path), rows)

                    header, body = path.read_text(encoding='utf-8-sig').split('\n', 1)
                    extra = header + ',"diagnostic"\n' + body.replace('\n', ',"0"\n')
                    path.write_text(extra, encoding='utf-8')
                    if extra_allowed:
                        self.assertEqual(replay_timing.read_replay_csv(path)[0]['diagnostic'], '0')
                    else:
                        with self.assertRaisesRegex(ValueError, 'expected header'):
                            replay_timing.read_replay_csv(path)

            path.write_text('"frame"x,t_ms\n0,0\n', encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'malformed CSV'):
                replay_timing.read_replay_csv(path)

    # Mutates missing, empty, malformed, stale, mismatched and truncated Vulkan timing/replay inputs and requires closed failures.
    def test_negative_fixtures_fail_closed(self):
        # Writes a fresh stationary fixture, applies one mutation, and requires replay_timing.load_run to raise.
        def rejected(mutate):
            lines, timing, replay = stationary_fixture()
            with tempfile.TemporaryDirectory() as directory:
                log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
                mutate(log, timing_path, replay_path)
                with self.assertRaises((ValueError, OSError, UnicodeError, csv.Error)):
                    replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)

        rejected(lambda log, timing, replay: timing.unlink())
        rejected(lambda log, timing, replay: replay.unlink())
        rejected(lambda log, timing, replay: log.unlink())
        rejected(lambda log, timing, replay: timing.write_bytes(b''))
        rejected(lambda log, timing, replay: replay.write_bytes(b''))
        rejected(lambda log, timing, replay: log.write_bytes(b''))
        rejected(lambda log, timing, replay: log.write_bytes(b'\xff'))
        rejected(lambda log, timing, replay: timing.write_text(
            'engine_frame,replay_frame\n0,0\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: timing.write_text(
            ','.join(replay_timing.TIMING_COLUMNS) + '\n0,0,0\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: timing.write_text(
            ','.join(replay_timing.TIMING_COLUMNS) + '\n"unterminated\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: log.write_text(
            log.read_text(encoding='utf-8').replace('replay.timing.csv', 'stale.timing.csv'),
            encoding='utf-8'))
        rejected(lambda log, timing, replay: log.write_text(
            log.read_text(encoding='utf-8').replace('seg:still frame=', 'seg:still frame=9999 #'),
            encoding='utf-8'))

        # Increments each seg:still log marker frame to mismatch the CSV marker.
        def marker_mismatch(log, timing, replay):
            lines = log.read_text(encoding='utf-8').splitlines()
            for index, line in enumerate(lines):
                if 'immersion_replay: marker seg:still ' in line:
                    prefix, frame = line.rsplit('frame=', 1)
                    lines[index] = f'{prefix}frame={int(frame) + 1}'
            log.write_text('\n'.join(lines), encoding='utf-8')
        rejected(marker_mismatch)
        rejected(lambda log, timing, replay: log.write_text(
            '\n'.join(line for line in log.read_text(encoding='utf-8').splitlines()
                      if 'immersion_replay: marker seg:still ' not in line), encoding='utf-8'))

        # Drops the final row from a timing or replay CSV to test truncation rejection.
        def partial(path):
            lines = path.read_text(encoding='utf-8').splitlines()
            path.write_text('\n'.join(lines[:-1]) + '\n', encoding='utf-8')
        rejected(lambda log, timing, replay: partial(timing))
        rejected(lambda log, timing, replay: partial(replay))

        # Rewrites a CSV with the supplied rows and exact column order.
        def rewrite(path, rows, columns):
            with path.open('w', encoding='utf-8', newline='') as stream:
                writer = csv.DictWriter(stream, fieldnames=columns)
                writer.writeheader()
                writer.writerows(rows)

        # Builds a mutation that changes one timing CSV field at row 10 and expects rejection.
        def timing_case(column, value):
            # Changes the selected timing field at row 10 and rewrites the CSV.
            def mutate(log, timing, replay):
                rows = replay_timing.read_timing_csv(timing)
                rows[10][column] = value
                rewrite(timing, rows, replay_timing.TIMING_COLUMNS)
            rejected(mutate)

        # Builds a mutation that changes one replay CSV field at row 10 and expects rejection.
        def replay_case(column, value):
            # Changes the selected replay field at row 10 and rewrites the CSV.
            def mutate(log, timing, replay):
                rows = replay_timing.read_replay_csv(replay)
                rows[10][column] = value
                rewrite(replay, rows, replay_timing.VULKAN_REPLAY_COLUMNS)
            rejected(mutate)

        for column, value in (('engine_frame', '9999'), ('play_frame', '9999'),
                              ('last_sample', '1'), ('seg_name', 'still'), ('flash', '1')):
            timing_case(column, value)
        for column, value in (('marker', 'seg:still'), ('dt', '0.02'), ('t_ms', '-1'),
                              ('pip', '2'), ('z', 'nan')):
            replay_case(column, value)

        # Sets row 10 frame_ms to NaN and requires rejection.
        def bad_time(log, timing, replay):
            rows = replay_timing.read_timing_csv(timing)
            rows[10]['frame_ms'] = 'nan'
            rewrite(timing, rows, replay_timing.TIMING_COLUMNS)
        rejected(bad_time)

    # Checks reference dev_frame against direct and loaded timing rows and rejects a foreign engine-frame sequence.
    def test_reference_start_dev_frame_cross_check(self):
        lines, timing, replay = stationary_fixture()
        reference = ('immersion_sim: reference start tick=359 dev_frame=1000 '
                     'ms=13590 rng_reseeded=1 physics_remainder_reset=1')
        reference_lines = [lines[0], reference] + lines[1:]
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(
                directory, 'replay', reference_lines, timing, replay)
            run = replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            self.assertEqual(run['log']['reference_dev_frame'], 1000)
            self.assertEqual(run['engine_frames'][0], 1000)

            # A foreign timing CSV can retain consecutive frames and the same row
            # count while starting at another run's device frame.
            swapped = [dict(row, engine_frame=str(2000 + index))
                       for index, row in enumerate(timing)]
            message = ('reference start dev_frame=1000 does not match '
                       'first timing engine_frame=2000')
            with self.assertRaisesRegex(ValueError, message):
                replay_timing.validate_records(
                    reference_lines, swapped, replay, timing_path, replay_path, str(log),
                    expected_fixed_dt=0.01)
            with timing_path.open('w', encoding='utf-8', newline='') as stream:
                writer = csv.DictWriter(stream, fieldnames=replay_timing.TIMING_COLUMNS)
                writer.writeheader()
                writer.writerows(swapped)
            with self.assertRaisesRegex(ValueError, message):
                replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)

    # Requires malformed and duplicate immersion_sim reference records to reach the direct reader as errors.
    def test_reference_start_log_negatives_reach_direct_reader(self):
        lines, timing, replay = stationary_fixture()
        reference = ('immersion_sim: reference start tick=359 dev_frame=1000 '
                     'ms=13590 rng_reseeded=1 physics_remainder_reset=1')
        cases = (
            ('malformed', ['immersion_sim: reference start tick=359 dev_frame=1000']),
            ('duplicate', [reference, reference]),
        )
        for name, reference_lines in cases:
            with self.subTest(name), tempfile.TemporaryDirectory() as directory:
                log, timing_path, replay_path = write_fixture(
                    directory, 'replay', [lines[0]] + reference_lines + lines[1:], timing, replay)
                with self.assertRaisesRegex(ValueError, 'immersion_sim reference start'):
                    replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)

    # Rejects a timing CSV without its final newline and a still segment missing seg_end.
    def test_unclosed_segment_and_missing_final_newline_fail(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            timing_path.write_bytes(timing_path.read_bytes().rstrip(b'\r\n'))
            with self.assertRaisesRegex(ValueError, 'no final newline'):
                replay_timing.load_run(log, timing_path, replay_path)

        lines, timing, replay = stationary_fixture()
        start = next(index for index, row in enumerate(timing) if row['marker'] == 'seg:still')
        for index in range(start, len(timing)):
            timing[index]['seg_name'] = 'still'
            if timing[index]['marker'] == 'seg_end':
                timing[index]['marker'] = ''
            replay[index]['marker'] = timing[index]['marker']
        lines = [line for line in lines if 'immersion_replay: marker seg_end ' not in line]
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            with self.assertRaisesRegex(ValueError, 'unclosed segment'):
                replay_timing.load_run(log, timing_path, replay_path)

    # Requires legacy.validate and require_historical_metrics to refuse unavailable historical metrics.
    def test_historical_metrics_are_not_fabricated(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, _ = write_fixture(directory, 'replay', lines, timing, replay)
            with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
                legacy.validate(log, timing_path)
            with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
                replay_timing.require_historical_metrics()

    # Builds a 30-run measured overhead archive and checks qualification, validator calls and historical exclusions.
    def test_overhead_measured_archive(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            start = datetime(2026, 12, 12, tzinfo=timezone.utc)
            for index, run_id in enumerate(overhead.ORDER):
                arm = run_id[-1]
                folder = root / run_id
                folder.mkdir()
                run_lines = [line for line in lines if arm not in 'abc' or not line.startswith('R4ALIGN')]
                log, timing_path, replay_path = write_fixture(folder, 'replay', run_lines, timing, replay)
                clean = arm in 'ab'
                meta = {
                    'id': run_id, 'revision': ('a' if clean else 'e') * 40,
                    'exe_sha256': ('b' if clean else 'c') * 64,
                    **{key + '_sha256': 'd' * 64 for key in ('profile', 'save', 'imr', 'content')},
                    'csv': timing_path.name, 'csv_sha256': digest(timing_path),
                    'replay_csv': replay_path.name, 'replay_csv_sha256': digest(replay_path),
                    'log_sha256': digest(log), 'args': (overhead.FLAGS[arm] + overhead.TAIL).lstrip(),
                    'started': (start + timedelta(seconds=index * 2)).isoformat(),
                    'ended': (start + timedelta(seconds=index * 2 + 1)).isoformat(), 'exit': 0,
                }
                (folder / 'run.json').write_text(json.dumps(meta), encoding='utf-8')
            with patch.object(overhead.stationary, 'validate', return_value={}) as validator:
                report = overhead.analyze(root)
            self.assertTrue(report['qualified'])
            self.assertEqual(len(report['runs']), 30)
            self.assertGreater(validator.call_count, 0)
            self.assertTrue(report['historical_exclusions'])

    # Builds measured series inputs and checks all modes, 400/256 counts and historical exclusions through a validating stub.
    def test_series_measured_archive(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            start = datetime(2026, 12, 12, tzinfo=timezone.utc)
            for index, run_id in enumerate(series.ORDER):
                mode = run_id[-1]
                flags = ' '.join(sorted(series.EXPECTED[mode]))
                meta = {
                    'revision': 'a' * 40, 'mode': run_id,
                    'command': f'-r4_stationary {flags} -start test',
                    **{name: 'b' * 64 for name in ('exe', 'profile', 'save', 'scenario')},
                    'start': (start + timedelta(seconds=index * 2)).isoformat(),
                    'end': (start + timedelta(seconds=index * 2 + 1)).isoformat(), 'exit': 0,
                }
                (root / f'{run_id}.json').write_text(json.dumps(meta), encoding='utf-8')
                log, _, _ = write_fixture(root, f'{run_id}-replay', lines, timing, replay)
                log.rename(root / f'{run_id}-game.log')

            # Adapts replay_timing records into the stationary report shape expected by series.analyze.
            def fake_validate(log_lines, rows, mode, path, **kwargs):
                run = replay_timing.validate_records(
                    log_lines, rows, kwargs['replay_rows'], path, kwargs['replay_path'],
                    path_prefix=kwargs['path_prefix'], expected_fixed_dt=0.01,
                )
                full = replay_timing.stationary_times(run, require_zoomed=True)
                matched = full[64:320]
                return {
                    'matched_frame_ms': {'count': len(matched), 'mean_ms': sum(matched) / len(matched),
                                         'p95_ms': max(matched)},
                    'counted': len(full), 'frame_ms_mean': sum(full) / len(full),
                    'frame_ms_p95': max(full), 'historical_exclusions': run['historical_exclusions'],
                }

            with patch.object(series.stationary, 'validate', side_effect=fake_validate) as validator:
                report = series.analyze(root)
            self.assertTrue(report['qualified'])
            self.assertEqual(len(validator.call_args_list), len(series.ORDER))
            self.assertEqual(report['runs']['1a']['full_segment']['count'], 400)
            self.assertEqual(report['runs']['1a']['matched_256']['count'], 256)
            self.assertTrue(report['historical_exclusions'])

    # Builds measured sun-pair inputs and checks qualified analysis with historical exclusions.
    def test_sun_pairs_measured_archive(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / 'inline.ltx').write_text('inline', encoding='utf-8')
            inline_hash = series.digest(root / 'inline.ltx')
            start = datetime(2026, 12, 12, tzinfo=timezone.utc)
            for index, run_id in enumerate(sun_pairs.ORDER):
                arm = run_id[-1]
                meta = {
                    'revision': 'a' * 40, 'exe': 'b' * 64, 'save': 'c' * 64,
                    'scenario': 'd' * 64, 'profile': 'e' * 64 if arm == 'a' else inline_hash,
                    'mode': run_id, 'exit': 0, 'command': '-r4_stationary -start test',
                    'start': (start + timedelta(seconds=index * 2)).isoformat(),
                    'end': (start + timedelta(seconds=index * 2 + 1)).isoformat(),
                }
                (root / f'{run_id}.json').write_text(json.dumps(meta), encoding='utf-8')
                (root / f'{run_id}-end.ltx').write_text(
                    'r_mt_sun_draw ' + ('on' if arm == 'a' else 'off'), encoding='utf-8')
                log, _, _ = write_fixture(root, f'{run_id}-replay', lines, timing, replay)
                log.rename(root / f'{run_id}-game.log')
            report = sun_pairs.analyze(root, 'control')
            self.assertTrue(report['qualified'])
            self.assertEqual(len(report['runs']), len(sun_pairs.ORDER))
            self.assertTrue(report['historical_exclusions'])

    # Rejects a legacy .bench.csv path when a live .timing.csv input is required.
    def test_old_bench_suffix_is_not_accepted_as_live_timing(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ValueError, 'timing CSV'):
                replay_timing.load_run(Path(directory) / 'game.log',
                                       Path(directory) / 'move.bench.csv')


if __name__ == '__main__':
    unittest.main()
