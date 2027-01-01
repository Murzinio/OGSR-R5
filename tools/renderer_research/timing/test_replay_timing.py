# Tests for timing/replay_timing.py: measured timing/replay fixtures and archive consumers across the timing tools.
import csv
from datetime import datetime, timedelta, timezone
import hashlib
import json
import subprocess
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))

import engine_timeline
import game_audit
import legacy
import movement
import overhead
import pressure
import r5_pairs
import replay_timing
import series
import stationary
import sun_pairs
from test_engine_timeline import make_lines as make_timeline_lines


# Builds aligned timing/replay rows with flash, segment, zoom and action markers for synthetic runs.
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
            'engine_frame': str(1000 + index),
            'replay_frame': str(index),
            'play_frame': '-1' if flash else str(play),
            'frame_ms': str(10.0 + (index % 5) * 0.25),
            'seg_name': segment_name if in_segment else '',
            'marker': marker,
            'flash': '1' if flash else '0',
            'zoomed': '1' if zoomed else '0',
            'last_sample': '1' if index == count - 1 else '0',
        })
        replay.append({
            'frame': str(index), 't_ms': str(index * 10.0), 'dt': '0.01',
            'zoom': '1' if zoomed else '0', 'in_dx': '0', 'in_dy': '0',
            'cam_yaw': '0', 'cam_pitch': '0', 'actions': actions, 'marker': marker,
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


# Builds the three-segment movement fixture with 400 rows per segment and aligned replay/timing records.
def movement_fixture():
    timing = []
    replay = []
    markers = []
    flashes = []
    play = 0

    # Appends one aligned timing/replay row and tracks play, flash and segment markers.
    def add(marker='', segment='', flash=False, zoomed=False, actions=''):
        nonlocal play
        index = len(timing)
        if marker and marker != 'flash':
            markers.append((marker, index))
        if flash:
            flashes.append(index)
        timing.append({
            'engine_frame': str(1000 + index), 'replay_frame': str(index),
            'play_frame': '-1' if flash else str(play),
            'frame_ms': str(10.0 + (index % 5) * 0.25),
            'seg_name': segment, 'marker': marker,
            'flash': '1' if flash else '0', 'zoomed': '1' if zoomed else '0',
            'last_sample': '0',
        })
        replay.append({
            'frame': str(index), 't_ms': str(index * 10.0), 'dt': '0.01',
            'zoom': '1' if zoomed else '0', 'in_dx': '0', 'in_dy': '0',
            'cam_yaw': '0', 'cam_pitch': '0', 'actions': actions, 'marker': marker,
        })
        if not flash:
            play += 1

    for _ in range(3):
        add(marker='flash', flash=True)
    for _ in range(5):
        add()
    for name in movement.SEGMENTS:
        for index in range(movement.ROWS_PER_SEGMENT):
            zoomed = name == 'zoom' and 50 <= index < 350
            actions = 'wpn_zoom' if zoomed else 'forward' if name == 'walk' else ''
            add(marker=f'seg:{name}' if index == 0 else '', segment=name,
                zoomed=zoomed, actions=actions)
        add(marker='seg_end')
        for _ in range(3):
            add()
    for _ in range(2):
        add()
    timing[-1]['last_sample'] = '1'
    lines = ['immersion_replay: start c:\\move.imr csv=c:\\move.csv']
    lines += [f'immersion_replay: flash frame={frame}' for frame in flashes]
    lines += [f'immersion_replay: marker {label} frame={frame}' for label, frame in markers]
    lines += [f'immersion_timing_pacing: present_samples={len(timing)} max_fps_lock=0 vsync_frames=0 vulkan_frames=0',
              f'immersion_timing: done frames={len(timing)} csv=c:\\move.timing.csv',
              f'immersion_replay: done frames={len(timing)} csv=c:\\move.csv']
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
        writer = csv.DictWriter(stream, fieldnames=replay_timing.REPLAY_COLUMNS)
        writer.writeheader()
        writer.writerows(replay)
    log_path.write_text('\n'.join(lines), encoding='utf-8')
    return log_path, timing_path, replay_path


# Exercise measured replay loading, validation and the downstream timing archive readers.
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

    # Loads the still fixture and checks 400 counted rows, 256 matched rows, start frame 253 and historical exclusions.
    def test_stationary_measured_fixture(self):
        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            run = replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            report = stationary.validate(
                lines, run['timing_rows'], 'control', timing_path.resolve(),
                replay_rows=run['replay_rows'], replay_path=replay_path.resolve(),
            )
            self.assertEqual(report['counted'], 400)
            self.assertEqual(report['matched_frame_ms']['count'], 256)
            self.assertEqual(report['start_replay_frame'], 253)
            self.assertTrue(report['historical_exclusions'])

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

    # Validates all three 400-row movement segments and historical exclusions from measured CSVs.
    def test_movement_measured_fixture(self):
        lines, timing, replay = movement_fixture()
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'move', lines, timing, replay)
            result = movement.validate(log, timing_path)
            self.assertEqual(set(result), set(movement.SEGMENTS))
            self.assertTrue(all(len(result[name]) == 400 for name in movement.SEGMENTS))
            self.assertTrue(result.historical_exclusions)

    # Mutates missing, empty, malformed, stale, mismatched and truncated timing/replay inputs and requires closed failures.
    def test_negative_fixtures_fail_closed(self):
        # Writes a fresh movement fixture, applies one mutation, and requires movement.validate to raise.
        def rejected(mutate):
            lines, timing, replay = movement_fixture()
            with tempfile.TemporaryDirectory() as directory:
                log, timing_path, replay_path = write_fixture(directory, 'move', lines, timing, replay)
                mutate(log, timing_path, replay_path)
                with self.assertRaises((ValueError, OSError, UnicodeError, csv.Error)):
                    movement.validate(log, timing_path)

        rejected(lambda log, timing, replay: timing.unlink())
        rejected(lambda log, timing, replay: replay.unlink())
        rejected(lambda log, timing, replay: timing.write_bytes(b''))
        rejected(lambda log, timing, replay: log.write_bytes(b''))
        rejected(lambda log, timing, replay: log.write_bytes(b'\xff'))
        rejected(lambda log, timing, replay: timing.write_text(
            'engine_frame,replay_frame\n0,0\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: timing.write_text(
            ','.join(replay_timing.TIMING_COLUMNS) + '\n0,0,0\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: timing.write_text(
            ','.join(replay_timing.TIMING_COLUMNS) + '\n"unterminated\n', encoding='utf-8'))
        rejected(lambda log, timing, replay: log.write_text(
            log.read_text(encoding='utf-8').replace('move.timing.csv', 'stale.timing.csv'),
            encoding='utf-8'))
        rejected(lambda log, timing, replay: log.write_text(
            log.read_text(encoding='utf-8').replace('seg:zoom frame=', 'seg:zoom frame=9999 #'),
            encoding='utf-8'))

        # Increments each seg:zoom log marker frame to mismatch the CSV marker.
        def marker_mismatch(log, timing, replay):
            lines = log.read_text(encoding='utf-8').splitlines()
            for index, line in enumerate(lines):
                if 'immersion_replay: marker seg:zoom ' in line:
                    prefix, frame = line.rsplit('frame=', 1)
                    lines[index] = f'{prefix}frame={int(frame) + 1}'
            log.write_text('\n'.join(lines), encoding='utf-8')
        rejected(marker_mismatch)
        rejected(lambda log, timing, replay: log.write_text(
            '\n'.join(line for line in log.read_text(encoding='utf-8').splitlines()
                      if 'immersion_replay: marker seg:zoom ' not in line), encoding='utf-8'))

        # Drops the final timing row to test truncated-input rejection.
        def partial(log, timing, replay):
            lines = timing.read_text(encoding='utf-8').splitlines()
            timing.write_text('\n'.join(lines[:-1]) + '\n', encoding='utf-8')
        rejected(partial)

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
                rewrite(replay, rows, replay_timing.REPLAY_COLUMNS)
            rejected(mutate)

        for column, value in (('engine_frame', '9999'), ('play_frame', '9999'),
                              ('last_sample', '1'), ('seg_name', 'zoom'), ('flash', '1')):
            timing_case(column, value)
        for column, value in (('marker', 'seg:zoom'), ('dt', '0.02'), ('t_ms', '-1')):
            replay_case(column, value)

        # Sets row 10 frame_ms to NaN and requires rejection.
        def bad_time(log, timing, replay):
            rows = replay_timing.read_timing_csv(timing)
            rows[10]['frame_ms'] = 'nan'
            with timing.open('w', encoding='utf-8', newline='') as stream:
                writer = csv.DictWriter(stream, fieldnames=replay_timing.TIMING_COLUMNS)
                writer.writeheader(); writer.writerows(rows)
        rejected(bad_time)

    # Checks reference dev_frame against the first engine frame and rejects foreign, malformed or duplicate reference records.
    def test_reference_start_dev_frame_cross_check(self):
        lines, timing, replay = stationary_fixture()
        reference = ('immersion_sim: reference start tick=359 dev_frame=1000 '
                     'ms=13590 rng_reseeded=1 physics_remainder_reset=1')
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, replay_path = write_fixture(directory, 'replay', lines, timing, replay)
            log.write_text('\n'.join([lines[0], reference] + lines[1:]), encoding='utf-8')
            run = replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            self.assertEqual(run['log']['reference_dev_frame'], 1000)
            self.assertEqual(run['engine_frames'][0], 1000)

            # Rewrites timing rows so the reference-start cross-check can be exercised.
            def rewrite_timing(rows):
                with timing_path.open('w', encoding='utf-8', newline='') as stream:
                    writer = csv.DictWriter(stream, fieldnames=replay_timing.TIMING_COLUMNS)
                    writer.writeheader()
                    writer.writerows(rows)

            # Swapped in from another run: identical counts and consecutive
            # engine frames, but a different first engine_frame.
            rewrite_timing([dict(row, engine_frame=str(2000 + index))
                            for index, row in enumerate(timing)])
            with self.assertRaisesRegex(ValueError, 'reference start'):
                replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            rewrite_timing(timing)

            log.write_text('\n'.join([lines[0], reference.replace('dev_frame=1000', 'dev_frame=x')] + lines[1:]),
                           encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'reference start'):
                replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)
            log.write_text('\n'.join([lines[0], reference, reference] + lines[1:]), encoding='utf-8')
            with self.assertRaisesRegex(ValueError, 'reference start'):
                replay_timing.load_run(log, timing_path, replay_path, expected_fixed_dt=0.01)

    # Feeds the measured 256-row window through engine_timeline.analyze and checks alignment and mean frame time.
    def test_engine_timeline_measured_fixture(self):
        lines, timing, replay = stationary_fixture()
        timed = timing[253 + 64:253 + 320]
        timeline_lines = make_timeline_lines(timed, align=1253)
        lines = lines + timeline_lines[1:]
        with tempfile.TemporaryDirectory() as directory:
            log, timing_path, _ = write_fixture(directory, 'replay', lines, timing, replay)
            report = engine_timeline.analyze(log, timing_path)
            self.assertTrue(report['qualified'])
            self.assertEqual(report['frames'], 256)
            self.assertEqual(report['align_frame'], 1253)
            self.assertAlmostEqual(report['metrics']['frame_ms']['mean_ms'],
                                   sum(float(row['frame_ms']) for row in timed) / 256)

    # Builds a measured R5 archive and checks qualification plus HistoricalMetricsUnavailable from pressure, game_audit and legacy.
    def test_r5_pairs_measured_archive_and_historical_rejections(self):
        # Hashes measured archive files for run metadata.
        def digest(path):
            return hashlib.sha256(Path(path).read_bytes()).hexdigest()

        # Supplies R4 or R5 startup/presentation markers for each archive arm.
        def marker_lines(run_id):
            if run_id.endswith('r'):
                return ['R5START requested=renderer_r5',
                        'R5START active=renderer_r5 d3d12 11on12 vendor=10de device=2204 size=2560x1440 feature=c000',
                        'R5PRESENT first d3d12', 'R5END retired=700']
            return ['R5START requested=renderer_r4',
                    'R5START active=renderer_r4 d3d11 vendor=10de device=2204 size=2560x1440 feature=b100']

        lines, timing, replay = stationary_fixture()
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            start = datetime(2026, 12, 13, tzinfo=timezone.utc)
            for index, run_id in enumerate(r5_pairs.ORDER):
                folder = root / run_id
                folder.mkdir()
                run_lines = [lines[0], *marker_lines(run_id), *lines[1:]]
                log, timing_path, replay_path = write_fixture(folder, 'replay', run_lines, timing, replay)
                arm = run_id[-1]
                meta = {
                    'id': run_id, 'pressure': None, 'revision': 'd' * 40, 'exe_sha256': 'e' * 64,
                    **{key + '_sha256': 'f' * 64 for key in ('profile', 'save', 'imr', 'content')},
                    'csv': timing_path.name, 'csv_sha256': digest(timing_path),
                    'replay_csv': replay_path.name, 'replay_csv_sha256': digest(replay_path),
                    'log_sha256': digest(log), 'args': r5_pairs.ARGS[arm],
                    'started': (start + timedelta(seconds=index * 2)).isoformat(),
                    'ended': (start + timedelta(seconds=index * 2 + 1)).isoformat(), 'exit': 0,
                }
                (folder / 'run.json').write_text(json.dumps(meta), encoding='utf-8')
            report = r5_pairs.analyze(root)
            self.assertTrue(report['qualified'])
            self.assertEqual(len(report['runs']), 15)
            self.assertTrue(report['historical_exclusions'])
            with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
                pressure.analyze(root)
            with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
                game_audit.audit(root, False)
            with self.assertRaises(replay_timing.HistoricalMetricsUnavailable):
                legacy.validate(root / '1a' / 'game.log', root / '1a' / 'replay.timing.csv')

    # Checks PowerShell dry-run mode selection, replay names, conflicting flags and existing-input/shader refusals without launching the game.
    @unittest.skipUnless(sys.platform == 'win32' and shutil.which('pwsh'), 'requires Windows PowerShell 7.4+')
    def test_r5_dry_run_modes_with_upstream_shaders(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            game, output = root / 'game', root / 'out'
            replay_dir = game / '_appdata_/immersion_replay'
            shader_dir = game / 'gamedata/shaders/r3'
            for folder in (replay_dir, shader_dir, game / 'bin_x64', game / '_appdata_/logs',
                           game / '_appdata_/savedgames'):
                folder.mkdir(parents=True)
            source = Path(__file__).resolve().parents[3] / 'Game/Resources_SoC_1.0006/gamedata/shaders/r3'
            for slot in ('vs', 'ps'):
                shutil.copyfile(source / f'3dss_reticle.{slot}', shader_dir / f'3dss_reticle.{slot}')
            exe = root / 'test.exe'
            for path in (exe, game / 'bin_x64/xrEngine.exe', game / '_appdata_/user_ogsr.ltx',
                         game / '_appdata_/savedgames/test.sav'):
                path.touch()
            profile = game / 'profile-before.ltx'
            profile.write_bytes(b'r_aa_mode st_opt_dlss\r\n')
            cmd = ['pwsh', '-NoProfile', '-File', str(Path(__file__).with_name('run_r5.ps1')),
                   '-Game', str(game), '-Exe', str(exe), '-Revision', 'a' * 40, '-Output', str(output),
                   '-MatchedTaa']

            # Invokes run_r5.ps1 with additional dry-run flags and a 30-second timeout.
            def dry_run(*flags):
                return subprocess.run([*cmd, *flags], capture_output=True, text=True, timeout=30)

            for flags, replay_name in (((), 'r5_static.imr'), (('-Movement',), 'r5_motion.imr'),
                                       (('-Timeline',), 'r5_static.imr')):
                with self.subTest(flags=flags):
                    run = dry_run(*flags)
                    self.assertEqual(run.returncode, 0, run.stderr)
                    rows = run.stdout.splitlines()[1:]
                    self.assertEqual([row.split()[0] for row in rows], r5_pairs.ORDER)
                    self.assertTrue(all(replay_name in row and '-bg_window' in row for row in rows))
                    self.assertEqual('-r5_timeline' in rows[0], '-Timeline' in flags)
                    self.assertFalse(output.exists())

            run = dry_run('-Timeline', '-Movement')
            self.assertNotEqual(run.returncode, 0)
            self.assertIn('stationary matched TAA', run.stderr)
            installed = replay_dir / 'r5_static.imr'
            installed.touch()
            run = dry_run()
            self.assertNotEqual(run.returncode, 0)
            self.assertIn('replay already exists', run.stderr)
            installed.unlink()
            (shader_dir / '3dss_reticle.gs').touch()
            run = dry_run()
            self.assertNotEqual(run.returncode, 0)
            self.assertIn('upstream VS/PS reticle', run.stderr)
            self.assertFalse(output.exists())

    # Checks upstream reticle/replay hashes, matched-TAA summaries, historical pacing opt-in and changed-input rejection for still and zoom archives.
    def test_upstream_taa_archives(self):
        for segment in (None, 'zoom'):
            with self.subTest(segment=segment), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                shaders = root / 'upstream-reticle'
                shaders.mkdir()
                repo = Path(__file__).resolve().parents[3]
                source = repo / 'Game/Resources_SoC_1.0006/gamedata/shaders/r3'
                shader_paths = {}
                for slot in ('vs', 'ps'):
                    dest = shaders / f'3dss_reticle.{slot}'
                    dest.write_bytes((source / dest.name).read_bytes())
                    shader_paths[slot] = dest
                profile = root / 'profile-taa.ltx'
                profile.write_bytes(b'r_aa_mode st_opt_taa\r\n')
                replay_input = root / ('r5_motion.imr' if segment else 'r5_static.imr')
                replay_input.write_bytes(Path(__file__).with_name(replay_input.name).read_bytes())
                shader_hashes = {slot: series.digest(path) for slot, path in shader_paths.items()}
                start = datetime(2026, 12, 31, tzinfo=timezone.utc)
                lines, timing, replay = movement_fixture() if segment else stationary_fixture()
                for index, run_id in enumerate(r5_pairs.ORDER):
                    folder = root / run_id
                    folder.mkdir()
                    arm = run_id[-1]
                    renderer = 'renderer_r5' if arm == 'r' else 'renderer_r4'
                    backend = 'd3d12 11on12' if arm == 'r' else 'd3d11'
                    markers = [f'R5START requested={renderer}',
                               f'R5START active={renderer} {backend} vendor=10de device=2204 size=2560x1440 feature=b100',
                               'R5AA taa=1300 other=0']
                    if arm == 'r':
                        markers += ['R5PRESENT first d3d12', 'R5DEBUG enabled=0 errors=0 warnings=0', 'R5END retired=1300']
                    log, timed, normal = write_fixture(folder, 'move' if segment else 'replay', [*lines, *markers], timing, replay)
                    meta = {
                        'id': run_id, 'revision': 'd' * 40, 'exe_sha256': 'e' * 64, 'exit': 0,
                        'profile_sha256': series.digest(profile), 'save_sha256': 'f' * 64,
                        'imr_sha256': series.digest(replay_input), 'content_sha256': 'f' * 64,
                        'csv': timed.name, 'csv_sha256': series.digest(timed),
                        'replay_csv': normal.name, 'replay_csv_sha256': series.digest(normal),
                        'log_sha256': series.digest(log), 'shaders': shader_hashes,
                        'args': r5_pairs.UPSTREAM_ARGS[arm].replace('r4_static.imr', replay_input.name),
                        'started': (start + timedelta(seconds=index * 2)).isoformat(),
                        'ended': (start + timedelta(seconds=index * 2 + 1)).isoformat(),
                    }
                    (folder / 'run.json').write_text(json.dumps(meta), encoding='utf-8')
                report = r5_pairs.analyze(root, matched_taa=True, segment=segment)
                self.assertEqual(report['upstream_reticle_sha256'], shader_hashes)
                self.assertEqual(set(report['summary']), {'B-A', 'R-M'})
                with self.assertRaisesRegex(ValueError, 'requires --matched-taa'):
                    r5_pairs.analyze(root, segment=segment)

                original = replay_input.read_bytes()
                replay_input.write_bytes(original + b'\ncmd pip_bench replay\n')
                with self.assertRaisesRegex(ValueError, 'upstream replay route changed'):
                    r5_pairs.analyze(root, True, segment)
                replay_input.write_bytes(original)
                target = root / '0a' / 'run.json'
                original = target.read_text(encoding='utf-8')
                meta = json.loads(original)
                meta['imr_sha256'] = sorted(r5_pairs.HISTORICAL_MOTION_SHA256)[0]
                target.write_text(json.dumps(meta), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'replay input hash mismatch'):
                    r5_pairs.analyze(root, True, segment)
                target.write_text(original, encoding='utf-8')

                log = target.with_name('game.log')
                original_log = log.read_bytes()
                log_lines = original_log.decode().splitlines()
                proof = next(line for line in log_lines if line.startswith('immersion_timing_pacing:'))
                meta = json.loads(original)
                log.write_text('\n'.join(line for line in log_lines if line != proof) + '\n', encoding='utf-8')
                meta['log_sha256'] = series.digest(log)
                target.write_text(json.dumps(meta), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'missing frame pacing evidence'):
                    r5_pairs.analyze(root, True, segment)
                historical = r5_pairs.analyze(root, True, segment, allow_historical=True)
                self.assertEqual(historical['missing_pacing_runs'], ['0a'])
                self.assertIn('historical .timing.csv archive', historical['qualification_scope'])
                log.write_bytes(original_log)
                target.write_text(original, encoding='utf-8')

                shader_paths['vs'].write_bytes(b'changed')
                with self.assertRaisesRegex(ValueError, 'differs from OGSR'):
                    r5_pairs.analyze(root, True, segment)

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
                    'csv': timing_path.name, 'csv_sha256': hashlib.sha256(timing_path.read_bytes()).hexdigest(),
                    'replay_csv': replay_path.name,
                    'replay_csv_sha256': hashlib.sha256(replay_path.read_bytes()).hexdigest(),
                    'log_sha256': hashlib.sha256(log.read_bytes()).hexdigest(),
                    'args': overhead.expected_args(arm),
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
                    'mode': run_id, 'exit': 0, 'command': '-r4_stationary',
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
                    'end': (start + timedelta(seconds=index * 2 + 1)).isoformat(),
                    'exit': 0,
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

    # Rejects a legacy .bench.csv path when a live .timing.csv input is required.
    def test_old_bench_suffix_is_not_accepted_as_live_timing(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaisesRegex(ValueError, 'timing CSV'):
                replay_timing.load_run(Path(directory) / 'game.log',
                                       Path(directory) / 'move.bench.csv')


if __name__ == '__main__':
    unittest.main()
