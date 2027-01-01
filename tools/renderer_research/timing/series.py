# Combined from the DX12 and Vulkan copies by claude-sonnet-5-6.
"""Validate and summarize a complete stationary timing series.

Measured archives require normal and ``.timing.csv`` CSVs and report excluded
fork-only PiP claims.  Bench-only archives use the explicitly historical
validator and are never mixed into a measured archive.
"""
import argparse
import csv
from datetime import datetime
from decimal import Decimal
import hashlib
import json
import ntpath
from pathlib import Path
import re
import statistics
import sys

import stationary
import replay_timing

ORDER = '1a 1b 1q 1d 2d 2q 2b 2a 3q 3a 3d 3b 4b 4d 4a 4q 5a 5q 5b 5d'.split()
MODES = {'a': 'control', 'b': 'control', 'q': 'queries', 'd': 'cpu-detail'}
FLAGS = {'-r4_capture', '-r4_capture_pip_window', '-r4_cpu', '-r4_cpu_detail', '-r4_draw_capture'}
EXPECTED = {'a': set(), 'b': set(), 'q': {'-r4_capture', '-r4_capture_pip_window'},
            'd': {'-r4_cpu', '-r4_cpu_detail'}}
HEX = re.compile(r'[0-9a-fA-F]{64}\Z')
REV = re.compile(r'[0-9a-fA-F]{40}\Z')
LOG_PATH = re.compile(r'\[pip_bench\] replay started tag=\S+ fixed_dt=\S+ csv=(.+)$')
TIMING_PATH = re.compile(r'immersion_timing: done frames=[0-9]+ csv=(.+)$')
REPLAY_PATH = re.compile(r'immersion_replay: done frames=[0-9]+ csv=(.+)$')


# Raises ValueError with the message when the condition does not hold.
def require(condition, message):
    if not condition:
        raise ValueError(message)


# SHA-256 of a file's bytes; hashes run artifacts, never this source file.
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


# JSON object pairs hook refusing duplicate keys.
def unique_json(pairs):
    result = {}
    for key, value in pairs:
        require(key not in result, 'duplicate JSON key: ' + key)
        result[key] = value
    return result


# Checks an ISO timestamp string and returns its datetime.
def timestamp(value):
    require(isinstance(value, str) and re.fullmatch(r'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d+)?(?:Z|[+-]\d\d:\d\d)', value), 'invalid ISO timestamp')
    try:
        parsed = datetime.fromisoformat(value.replace('Z', '+00:00')).replace(microsecond=0)
        fraction = re.search(r':\d\d(?:\.(\d+))?(?:Z|[+-]\d\d:\d\d)$', value).group(1)
        return parsed, Decimal('0.' + (fraction or '0'))
    except ValueError as exc:
        raise ValueError('invalid ISO timestamp') from exc


# Analyses an archive-shaped series directory (many small runs) into matches.
def _analyze_archive(directory, measured=False):
    directory = Path(directory)
    require(directory.is_dir(), 'series directory missing')
    entries = list(directory.iterdir())
    if measured:
        require(not any(p.name.lower().endswith('.bench.csv') for p in entries),
                'historical bench CSV mixed into a measured series')
    for path in entries:
        pattern = r'[^-]+-.*(?:\.log|\.csv)' if measured else r'[^-]+-.*(?:\.log|\.bench\.csv)'
        if re.fullmatch(pattern, path.name, re.IGNORECASE):
            require(path.name.split('-', 1)[0] in ORDER, 'unexpected archived file: ' + path.name)
    runs = {}
    common = None
    baseline = None
    previous_end = None
    for run_id in ORDER:
        prefix = run_id + '-'
        # The unique file in an archive with a prefix and suffix; requires exactly one.
        def one(suffix):
            matches = [p for p in entries if p.name.startswith(prefix) and p.name.lower().endswith(suffix)]
            require(len(matches) == 1 and matches[0].is_file(), f'{run_id}: expected exactly one {suffix} file')
            return matches[0]
        # The unique measured (timing or replay) file with a prefix; requires exactly one.
        def one_measured(suffix):
            predicate = replay_timing.is_timing_path if suffix == 'timing' else replay_timing.is_replay_path
            matches = [p for p in entries if p.name.startswith(prefix) and predicate(p.name)]
            require(len(matches) == 1 and matches[0].is_file(),
                    f'{run_id}: expected exactly one {suffix} CSV file')
            return matches[0]
        meta_path = directory / (run_id + '.json')
        require(meta_path.is_file(), f'{run_id}: missing metadata')
        meta = json.loads(meta_path.read_text(encoding='utf-8-sig'), object_pairs_hook=unique_json)
        require(isinstance(meta, dict) and meta.get('mode') == run_id, f'{run_id}: metadata mode mismatch')
        require(type(meta.get('exit')) is int and meta['exit'] == 0, f'{run_id}: nonzero or invalid exit')
        revision = meta.get('revision')
        require(isinstance(revision, str) and REV.fullmatch(revision), f'{run_id}: invalid revision')
        for field in ('exe', 'profile', 'save', 'scenario'):
            require(isinstance(meta.get(field), str) and HEX.fullmatch(meta[field]), f'{run_id}: invalid {field} SHA256')
        identity = tuple(meta[x].lower() for x in ('revision', 'exe', 'profile', 'save', 'scenario'))
        if common is None:
            common = identity
        require(identity == common, f'{run_id}: revision or input hash mismatch')
        start, end = timestamp(meta.get('start')), timestamp(meta.get('end'))
        require(start < end and (previous_end is None or start >= previous_end), f'{run_id}: timestamps overlap or are out of order')
        previous_end = end
        command = meta.get('command')
        require(isinstance(command, str), f'{run_id}: invalid command')
        tokens = command.split()
        # -nodlssg is gone from live launches: a measured capture must not carry it,
        # a historical archive carries it at most once.
        require(tokens.count('-r4_stationary') == 1 and tokens.count('-nodlssg') <= 1, f'{run_id}: missing or duplicate required flags')
        if measured:
            require('-nodlssg' not in tokens, f'{run_id}: retired -nodlssg in a measured capture')
        actual = [token for token in tokens if token in FLAGS]
        require(set(actual) == EXPECTED[run_id[-1]] and len(actual) == len(set(actual)), f'{run_id}: invalid mode flags')
        base = tuple(token for token in tokens if token not in FLAGS)
        if baseline is None:
            baseline = base
        require(base == baseline, f'{run_id}: command mismatch')
        log = one('.log')
        if measured:
            bench = one_measured('timing')
            replay = one_measured('replay')
        else:
            bench = one('.bench.csv')
        lines = log.read_bytes().decode('utf-8-sig').splitlines()
        if measured:
            paths = [m.group(1) for line in lines if (m := TIMING_PATH.search(line))]
            replay_paths = [m.group(1) for line in lines if (m := REPLAY_PATH.search(line))]
            require(len(paths) == 1 and len(replay_paths) == 1 and
                    ntpath.basename(paths[0]).lower() == bench.name[len(prefix):].lower() and
                    ntpath.basename(replay_paths[0]).lower() == replay.name[len(prefix):].lower(),
                    f'{run_id}: archived CSV filename mismatch')
            rows = replay_timing.read_timing_csv(bench)
            replay_rows = replay_timing.read_replay_csv(replay)
            validated = stationary.validate(
                lines, rows, MODES[run_id[-1]], bench.resolve(),
                replay_rows=replay_rows, replay_path=replay.resolve(), path_prefix=prefix,
            )
        else:
            paths = [m.group(1) for line in lines if (m := LOG_PATH.search(line))]
            require(len(paths) == 1 and ntpath.basename(paths[0]).lower() == bench.name[len(prefix):].lower(), f'{run_id}: archived CSV filename mismatch')
            with bench.open(encoding='utf-8-sig', newline='') as stream:
                reader = csv.DictReader(stream, strict=True)
                require(reader.fieldnames and len(reader.fieldnames) == len(set(reader.fieldnames)), f'{run_id}: missing or duplicate CSV header')
                rows = list(reader)
            validated = stationary.validate(lines, rows, MODES[run_id[-1]], paths[0])
        run = {'mode': MODES[run_id[-1]], 'metadata_sha256': digest(meta_path),
               'log_sha256': digest(log), 'log': log.name,
               'matched_256': validated['matched_frame_ms'],
               'full_segment': {'count': validated['counted'], 'mean_ms': validated['frame_ms_mean'], 'p95_ms': validated['frame_ms_p95']}}
        if measured:
            run.update(timing_csv_sha256=digest(bench), replay_csv_sha256=digest(replay),
                       timing_csv=bench.name, replay_csv=replay.name,
                       historical_exclusions=validated['historical_exclusions'])
        else:
            run.update(bench_csv_sha256=digest(bench), bench_csv=bench.name)
        runs[run_id] = run
    blocks = []
    for number in range(1, 6):
        block = {'block': number}
        for window in ('matched_256', 'full_segment'):
            block[window] = {}
            for metric in ('mean_ms', 'p95_ms'):
                a, b, q, d = (runs[f'{number}{x}'][window][metric] for x in 'abqd')
                block[window][metric] = {'B-A': b-a, 'Q-(A+B)/2': q-(a+b)/2, 'D-(A+B)/2': d-(a+b)/2}
        blocks.append(block)
    summary = {}
    for window in ('matched_256', 'full_segment'):
        summary[window] = {}
        for metric in ('mean_ms', 'p95_ms'):
            summary[window][metric] = {}
            for comparison in ('B-A', 'Q-(A+B)/2', 'D-(A+B)/2'):
                values = [b[window][metric][comparison] for b in blocks]
                summary[window][metric][comparison] = {'median': statistics.median(values), 'min': min(values), 'max': max(values)}
    report = {'qualified': True, 'identity': dict(zip(('revision', 'exe', 'profile', 'save', 'scenario'), common)),
              'order': ORDER, 'runs': runs, 'blocks': blocks, 'summary': summary}
    if measured:
        report['qualification_scope'] = 'measured timing and requested R4 capture; fork-only PiP metrics excluded'
        report['historical_exclusions'] = list(replay_timing.HISTORICAL_EXCLUSIONS)
    else:
        report['qualification_scope'] = 'historical .bench.csv archive; not measured .timing.csv'
        report['historical_exclusions'] = ['measured .timing.csv validation is not applicable to this archive']
    return report


# Analyses one series directory (archive or measured layout) into the report.
def analyze(directory):
    directory = Path(directory)
    require(directory.is_dir(), 'series directory missing')
    entries = list(directory.iterdir())
    measured = replay_timing.archive_uses_timing(entries)
    return _analyze_archive(directory, measured)


# Entry point: analyses the series directory and prints the report.
def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('series_dir', type=Path)
    args = parser.parse_args(argv)
    try:
        print(json.dumps(analyze(args.series_dir), indent=2, allow_nan=False))
        return 0
    except (OSError, UnicodeError, csv.Error, ValueError, KeyError, TypeError) as exc:
        print(json.dumps({'qualified': False, 'error': str(exc)}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
