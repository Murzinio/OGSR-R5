# Combined from the DX12 and Vulkan copies by claude-sonnet-5-6.
"""Validate and compare five ordered sun-draw on/off pairs."""
import argparse
import csv
import json
import ntpath
from pathlib import Path
import re
import statistics
import sys

import series
import stationary
import replay_timing

ORDER = '1a 1b 2b 2a 3a 3b 4b 4a 5a 5b'.split()
VIEWS = ('pip', 'main')


# Analyses an archive series in control or cpu-detail mode into per-arm pair data.
def _analyze_archive(directory, mode, measured=False):
    require = series.require
    require(mode in ('control', 'cpu-detail'), 'invalid mode')
    directory = Path(directory)
    require(directory.is_dir(), 'series directory missing')
    entries = list(directory.iterdir())
    if measured:
        require(not any(p.name.lower().endswith('.bench.csv') for p in entries),
                'historical bench CSV mixed into a measured series')
    for path in entries:
        pattern = r'[^-]+-.*(?:\.log|\.csv)' if measured else r'[^-]+-.*(?:\.log|\.bench\.csv)'
        if re.fullmatch(pattern, path.name, re.IGNORECASE):
            require(path.name.split('-', 1)[0] in ORDER + ['0s', '0i'], 'unexpected archived file: ' + path.name)
    runs, common, profiles, baseline, previous_end = {}, None, {}, None, None
    inline_hash = series.digest(directory / 'inline.ltx')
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
        meta = json.loads(meta_path.read_text(encoding='utf-8-sig'), object_pairs_hook=series.unique_json)
        require(isinstance(meta, dict) and meta.get('mode') == run_id, f'{run_id}: metadata mode mismatch')
        require(type(meta.get('exit')) is int and meta['exit'] == 0, f'{run_id}: invalid exit')
        revision = meta.get('revision')
        require(isinstance(revision, str) and series.REV.fullmatch(revision), f'{run_id}: invalid revision')
        for field in ('exe', 'profile', 'save', 'scenario'):
            require(isinstance(meta.get(field), str) and series.HEX.fullmatch(meta[field]), f'{run_id}: invalid {field} SHA256')
        identity = tuple(meta[x].lower() for x in ('revision', 'exe', 'save', 'scenario'))
        if common is None:
            common = identity
        require(identity == common, f'{run_id}: revision or input hash mismatch')
        arm = run_id[-1]
        profile = meta['profile'].lower()
        profiles.setdefault(arm, profile)
        require(profile == profiles[arm], f'{run_id}: profile hash mismatch within arm')
        if arm == 'b':
            require(profile == inline_hash, f'{run_id}: inline.ltx hash mismatch')
        start, end = series.timestamp(meta.get('start')), series.timestamp(meta.get('end'))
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
        actual = [t for t in tokens if t in series.FLAGS]
        expected = set() if mode == 'control' else {'-r4_cpu', '-r4_cpu_detail'}
        require(set(actual) == expected and len(actual) == len(set(actual)), f'{run_id}: invalid mode flags')
        if baseline is None:
            baseline = tokens
        require(tokens == baseline, f'{run_id}: command mismatch')
        end_path = one('-end.ltx')
        flags = re.findall(r'^\s*r_mt_sun_draw\s+(\S+)\s*(?:;[^\r\n]*)?$', end_path.read_text(encoding='utf-8-sig'), re.I | re.M)
        require(len(flags) == 1 and flags[0].lower() == ('on' if arm == 'a' else 'off'), f'{run_id}: invalid end.ltx sun flag')
        log = one('.log')
        if measured:
            bench = one_measured('timing')
            replay = one_measured('replay')
        else:
            bench = one('.bench.csv')
        lines = log.read_bytes().decode('utf-8-sig').splitlines()
        if measured:
            paths = [m.group(1) for line in lines if (m := series.TIMING_PATH.search(line))]
            replay_paths = [m.group(1) for line in lines if (m := series.REPLAY_PATH.search(line))]
            require(len(paths) == 1 and len(replay_paths) == 1 and
                    ntpath.basename(paths[0]).lower() == bench.name[len(prefix):].lower() and
                    ntpath.basename(replay_paths[0]).lower() == replay.name[len(prefix):].lower(),
                    f'{run_id}: archived CSV filename mismatch')
            rows = replay_timing.read_timing_csv(bench)
            replay_rows = replay_timing.read_replay_csv(replay)
            validated = stationary.validate(
                lines, rows, mode, bench.resolve(), replay_rows=replay_rows,
                replay_path=replay.resolve(), path_prefix=prefix,
            )
        else:
            paths = [m.group(1) for line in lines if (m := series.LOG_PATH.search(line))]
            require(len(paths) == 1 and ntpath.basename(paths[0]).lower() == bench.name[len(prefix):].lower(), f'{run_id}: archived CSV filename mismatch')
            with bench.open(encoding='utf-8-sig', newline='') as stream:
                reader = csv.DictReader(stream, strict=True)
                require(reader.fieldnames and len(reader.fieldnames) == len(set(reader.fieldnames)), f'{run_id}: missing or duplicate CSV header')
                rows = list(reader)
            validated = stationary.validate(lines, rows, mode, paths[0])
        run = {'metadata_sha256': series.digest(meta_path), 'log_sha256': series.digest(log),
               'end_ltx_sha256': series.digest(end_path), 'log': log.name,
               'matched_256': validated['matched_frame_ms']}
        if measured:
            run.update(timing_csv_sha256=series.digest(bench), replay_csv_sha256=series.digest(replay),
                       timing_csv=bench.name, replay_csv=replay.name,
                       historical_exclusions=validated['historical_exclusions'])
        else:
            run.update(bench_csv_sha256=series.digest(bench), bench_csv=bench.name)
        if mode == 'cpu-detail':
            capture = validated['capture']
            for view in VIEWS:
                spans = capture['views'][view]
                work = 'sun_draw' if arm == 'a' else 'sun_inline'
                other = 'sun_inline' if arm == 'a' else 'sun_draw'
                require(spans.get(work, {}).get('count') == 256 and other not in spans and spans.get('sun_sync', {}).get('count') == 256, f'{run_id}: invalid {view} sun work')
            # stationary has validated the ordering, ticks, and frequency of every record.
            records = [line[line.index('R4CPU'):].split() for line in lines if re.search(r'(?<!\w)R4CPU(?=\s|$)', line)]
            frequency = capture['frequency_hz']
            totals = []
            for i in range(256):
                views = [records[1 + 6*i + 2*j] for j in range(2)]
                totals.append(sum(int(v[16]) - int(v[15]) for v in views) * 1000 / frequency)
            run['cpu'] = {'views': {v: capture['views'][v]['sun_sync'] for v in VIEWS},
                          'total_sync': stationary.stats(totals), 'swap_wait': capture['swap_wait'],
                          'present_cpu': capture['present_cpu']}
        runs[run_id] = run
    require(profiles['a'] != profiles['b'], 'arm profiles must differ')
    blocks = []
    for n in range(1, 6):
        a, b = runs[f'{n}a'], runs[f'{n}b']
        # Per-metric difference (mean_ms, p95_ms) between a pair of runs.
        def difference(x, y):
            return {metric: y[metric] - x[metric] for metric in ('mean_ms', 'p95_ms')}
        block = {'block': n, 'matched_256': difference(a['matched_256'], b['matched_256'])}
        if mode == 'cpu-detail':
            block['cpu'] = {v: difference(a['cpu']['views'][v], b['cpu']['views'][v]) for v in VIEWS}
            block['cpu'].update({name: difference(a['cpu'][name], b['cpu'][name]) for name in ('total_sync', 'swap_wait', 'present_cpu')})
        blocks.append(block)
    # Per-metric median over a group of runs.
    def median(items):
        return {metric: statistics.median(item[metric] for item in items) for metric in ('mean_ms', 'p95_ms')}
    summary = {'matched_256': median([b['matched_256'] for b in blocks])}
    if mode == 'cpu-detail':
        summary['cpu'] = {name: median([b['cpu'][name] for b in blocks]) for name in (*VIEWS, 'total_sync', 'swap_wait', 'present_cpu')}
    report = {'qualified': True, 'mode': mode, 'order': ORDER,
              'identity': dict(zip(('revision', 'exe', 'save', 'scenario'), common)),
              'profiles': profiles, 'runs': runs, 'blocks': blocks, 'median_differences': summary}
    if measured:
        report['qualification_scope'] = 'measured timing and requested R4 capture; fork-only PiP metrics excluded'
        report['historical_exclusions'] = list(replay_timing.HISTORICAL_EXCLUSIONS)
    else:
        report['qualification_scope'] = 'historical .bench.csv archive; not measured .timing.csv'
        report['historical_exclusions'] = ['measured .timing.csv validation is not applicable to this archive']
    return report


# Analyses one series directory into sun-pair comparisons.
def analyze(directory, mode):
    directory = Path(directory)
    require = series.require
    require(directory.is_dir(), 'series directory missing')
    entries = list(directory.iterdir())
    measured = replay_timing.archive_uses_timing(entries)
    return _analyze_archive(directory, mode, measured)


# Entry point: analyses the series directory in the required --mode.
def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('series_dir', type=Path)
    parser.add_argument('--mode', required=True, choices=('control', 'cpu-detail'))
    args = parser.parse_args(argv)
    try:
        print(json.dumps(analyze(args.series_dir, args.mode), indent=2, allow_nan=False))
        return 0
    except (OSError, UnicodeError, csv.Error, ValueError, KeyError, TypeError) as exc:
        print(json.dumps({'qualified': False, 'error': str(exc)}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
