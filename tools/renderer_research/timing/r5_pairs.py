"""Validate and compare the fixed R4 vs R5 serial series.

CPU-only analyzer for the archive produced by run_r5.ps1 in its default
order. Each run must pass validation for its timing format and route. The
report compares per-run mean/p50/p95/p99, five per-block B-A
(R4-vs-R4 noise) and R-minus-mean(A,B) differences with spread and median,
and the ten R4 control p95 median with its .90 stretch.

Opt-in --matched-taa verifies the upstream OGSR VS/PS reticle bytes and
TAA markers for the 17-run series. Historical 23-run stock/overlay archives
retain their original shader and arm checks. Use --allow-historical to
validate older timing archives that lack pacing evidence. Timeline
diagnostics are validated separately by engine_timeline.py.
"""
import argparse
import csv
import hashlib
import json
import math
import ntpath
from pathlib import Path
import re
import statistics
import sys

import legacy
import series
import replay_timing

ORDER = ('0a 0r 1a 1b 1r 2r 2b 2a 3b 3a 3r 4r 4a 4b 5a 5r 5b').split()
WARMUPS = {'0a', '0r'}
TAA_ORDER = ('0s 0a 0r 1s 1a 1b 1r 2r 2b 2a 2s 3b 3s 3r 3a 4r 4a 4s 4b 5a 5r 5b 5s').split()
TAA_WARMUPS = {'0s', '0a', '0r'}
TAIL = r' -immersion_replay immersion_replay\r4_static.imr -start server(test/single/alife/load) client(localhost)'
# Current launchers no longer pass the removed -nodlssg switch; archives
# recorded while it existed carry it, and both forms stay valid.
ARGS = {'a': TAIL.lstrip(), 'b': TAIL.lstrip(), 'r': '-r5' + TAIL}
TAA_ARGS = {'s': TAIL.lstrip(), 'a': TAIL.lstrip(), 'b': TAIL.lstrip(), 'r': '-r5' + TAIL}
UPSTREAM_ARGS = {arm: args.replace('-immersion_replay', '-bg_window -immersion_replay')
                 for arm, args in ARGS.items()}
HISTORICAL_ARGS = {'a': '-nodlssg' + TAIL, 'b': '-nodlssg' + TAIL, 'r': '-nodlssg -r5' + TAIL}
HISTORICAL_TAA_ARGS = {'s': '-nodlssg' + TAIL, 'a': '-nodlssg' + TAIL, 'b': '-nodlssg' + TAIL, 'r': '-nodlssg -r5' + TAIL}
EXPECTED_RENDERER = {'a': 'renderer_r4', 'b': 'renderer_r4', 'r': 'renderer_r5'}
TAA_RENDERER = {'s': 'renderer_r4', 'a': 'renderer_r4', 'b': 'renderer_r4', 'r': 'renderer_r5'}
SHADER_SLOTS = ('vs', 'gs', 'ps')
# Git blobs from upstream OGSR 034e05a, normalized to LF.
UPSTREAM_RETICLE = {
    'vs': 'f40f414ce0f14f83440500e5b7aa8dccfd63acaacc15323b7be48e7dcf6b7335',
    'ps': '005bb5c07ae216a01b0149e0cffffe519aa9812e8df6dbd2d7b8444285230fb2',
}
# 8dcacd865's historical route, in Git blob and Windows checkout bytes.
HISTORICAL_MOTION_SHA256 = {
    '6004dc6a7193add25dbd510bc2f0eae6b053c3fd8dc0fe4e290ed6411eed5690',
    '93ad55def36802ae3031c1d5e170858ca573532ff38ba1452938fd5c69ed3e40',
}
SHADER_VARIANTS = ('stock', 'precise')
METRICS = ('mean_ms', 'p50_ms', 'p95_ms', 'p99_ms')
HEXWORD = re.compile(r'[0-9a-fA-F]+\Z')
SIZE = re.compile(r'[0-9]+x[0-9]+\Z')
REQUESTED = re.compile(r'R5START requested=(renderer_r4|renderer_r5)(?=\s|$)')
ACTIVE = re.compile(r'R5START active=(renderer_r4|renderer_r5)(?=\s|$)')
PRESENT = re.compile(r'R5PRESENT first d3d12(?=\s|$)')
RETIRED = re.compile(r'R5END retired=([0-9]+)(?=\s|$)')
AA = re.compile(r'R5AA taa=([0-9]+) other=0(?=\s|$)')
AA_MIN = 650
DEBUG = re.compile(r'R5DEBUG enabled=0 errors=0 warnings=0(?=\s|$)')
# A DLSS NOT AVAILABLE startup note is accepted (TAA is explicitly selected
# and the R5AA counters are the verification); an active fallback still fails.
BAD = re.compile(r'R5ERROR|R5FALLBACK|fallback', re.IGNORECASE)


# Validates count positive finite matched frame times; returns their statistics.
def stats(values, count=256):
    series.require(len(values) == count and all(type(x) in (int, float) and math.isfinite(x) and x > 0 for x in values), 'invalid matched frame times')
    ordered = sorted(values)
    return {'mean_ms': statistics.mean(values), **{f'p{p}_ms': ordered[math.ceil(p * len(ordered) / 100) - 1] for p in (50, 95, 99)}}


# Renderer/marker validation for one arm: expected renderer, no error lines, arm letter from run id.
def markers(run_id, lines, matched_taa=False):
    arm = run_id[-1]
    renderer = (TAA_RENDERER if matched_taa else EXPECTED_RENDERER)[arm]
    series.require(not any(BAD.search(line) for line in lines), f'{run_id}: renderer error or fallback')
    startup = [i for i, line in enumerate(lines) if 'R5START' in line]
    series.require(len(startup) == 2, f'{run_id}: missing, extra or malformed R5START marker')
    requested = [i for i in startup if REQUESTED.search(lines[i])]
    active = [i for i in startup if ACTIVE.search(lines[i])]
    series.require(len(requested) == 1 and len(active) == 1, f'{run_id}: missing, extra or malformed R5START marker')
    series.require(requested[0] < active[0], f'{run_id}: R5START requested must precede active')
    series.require(REQUESTED.search(lines[requested[0]]).group(1) == renderer, f'{run_id}: unexpected requested renderer')
    tokens = lines[active[0]][lines[active[0]].index('R5START'):].split()
    if arm == 'r':
        series.require(len(tokens) == 8 and tokens[1] == 'active=renderer_r5' and tokens[2] == 'd3d12' and tokens[3] == '11on12',
                       f'{run_id}: malformed R5 active marker')
    else:
        series.require(len(tokens) == 7 and tokens[1] == 'active=renderer_r4' and tokens[2] == 'd3d11',
                       f'{run_id}: malformed R5 active marker')
    fields = dict(token.split('=', 1) for token in tokens[-4:])
    series.require(set(fields) == {'vendor', 'device', 'size', 'feature'}, f'{run_id}: malformed R5 active marker')
    series.require(HEXWORD.fullmatch(fields['vendor']) is not None and HEXWORD.fullmatch(fields['device']) is not None,
                   f'{run_id}: invalid vendor or device')
    series.require(SIZE.fullmatch(fields['size']) is not None, f'{run_id}: invalid size')
    series.require(HEXWORD.fullmatch(fields['feature']) is not None, f'{run_id}: invalid feature')
    present = [i for i, line in enumerate(lines) if 'R5PRESENT' in line]
    retired = [i for i, line in enumerate(lines) if 'R5END' in line]
    if arm in 'abs':
        series.require(not present and not retired, f'{run_id}: unexpected R4 present or retired marker')
    else:
        series.require(len(present) == 1 and PRESENT.search(lines[present[0]]) is not None, f'{run_id}: missing, extra or malformed R5PRESENT marker')
        series.require(len(retired) == 1 and RETIRED.search(lines[retired[0]]) is not None, f'{run_id}: missing, extra or malformed R5END marker')
        series.require(active[0] < present[0] < retired[0], f'{run_id}: R5 markers out of order')
        series.require(int(RETIRED.search(lines[retired[0]]).group(1)) >= 650, f'{run_id}: retired frames below 650')
    if matched_taa:
        aa = [i for i, line in enumerate(lines) if AA.search(line)]
        series.require(len(aa) == 1, f'{run_id}: missing, extra or malformed R5AA marker')
        series.require(int(AA.search(lines[aa[0]]).group(1)) >= AA_MIN, f'{run_id}: R5AA taa frames below 650')
        series.require(active[0] < aa[0], f'{run_id}: R5AA marker out of order')
        debug = [i for i, line in enumerate(lines) if 'R5DEBUG' in line]
        if arm == 'r':
            series.require(len(debug) == 1 and DEBUG.search(lines[debug[0]]) is not None, f'{run_id}: missing, extra or malformed R5DEBUG marker')
            series.require(active[0] < debug[0] < retired[0], f'{run_id}: R5DEBUG marker out of order')
            series.require(aa[0] < retired[0], f'{run_id}: R5AA marker out of order')
        else:
            series.require(not debug, f'{run_id}: unexpected R4 R5DEBUG marker')
    return fields['vendor'].lower(), fields['device'].lower(), fields['size']


# Per-variant shader digests collected from the run folders.
def shader_digests(directory):
    digests = {}
    for variant in SHADER_VARIANTS:
        digests[variant] = {}
        for slot in SHADER_SLOTS:
            path = Path(directory) / variant / f'3dss_reticle.{slot}'
            series.require(path.is_file(), f'archived {variant} shader missing: 3dss_reticle.{slot}')
            digests[variant][slot] = series.digest(path)
    for slot in SHADER_SLOTS:
        series.require(digests['stock'][slot] != digests['precise'][slot], f'shader variant unchanged: 3dss_reticle.{slot}')
    return digests


# Digests of the upstream-reticle reference; refuses mixed upstream/historical trees.
def upstream_digests(directory):
    folder = directory / 'upstream-reticle'
    series.require(not any((directory / variant).exists() for variant in SHADER_VARIANTS),
                   'mixed upstream and historical shader evidence')
    series.require({p.name for p in folder.iterdir()} == {f'3dss_reticle.{slot}' for slot in UPSTREAM_RETICLE},
                   'expected exactly the upstream VS/PS reticle files')
    digests = {}
    for slot, expected in UPSTREAM_RETICLE.items():
        path = folder / f'3dss_reticle.{slot}'
        raw = path.read_bytes()
        series.require(hashlib.sha256(raw.replace(b'\r\n', b'\n')).hexdigest() == expected,
                       f'upstream reticle {slot} differs from OGSR 034e05a')
        digests[slot] = hashlib.sha256(raw).hexdigest()
    return digests


# Analyses one matched-pair series directory (optionally upstream TAA) into the report.
def analyze(directory, matched_taa=False, segment=None, *, allow_historical=False):
    directory = Path(directory)
    series.require(directory.is_dir(), 'series directory missing')
    upstream_taa = (directory / 'upstream-reticle').exists()
    series.require(matched_taa or not upstream_taa, 'upstream TAA evidence requires --matched-taa')
    overlay_taa = matched_taa and not upstream_taa
    order = TAA_ORDER if overlay_taa else ORDER
    warmups = TAA_WARMUPS if overlay_taa else WARMUPS
    if overlay_taa:
        allowed_args = {arm: (arg, HISTORICAL_TAA_ARGS[arm]) for arm, arg in TAA_ARGS.items()}
    elif upstream_taa:
        allowed_args = {arm: (arg,) for arm, arg in UPSTREAM_ARGS.items()}
    else:
        allowed_args = {arm: (arg, ARGS[arm], HISTORICAL_ARGS[arm]) for arm, arg in UPSTREAM_ARGS.items()}
    if segment is not None:
        import movement
        series.require(matched_taa and segment in movement.SEGMENTS, 'invalid movement mode')
    route_name = 'r5_motion.imr' if segment is not None else 'r5_static.imr' if upstream_taa else 'r4_static.imr'
    allowed_args = {arm: tuple(arg.replace('r4_static.imr', route_name) for arg in args)
                    for arm, args in allowed_args.items()}
    if upstream_taa:
        archived_route = (directory / route_name).read_bytes()
        live_route = Path(__file__).with_name(route_name).read_bytes().replace(b'\r\n', b'\n')
        series.require(archived_route.replace(b'\r\n', b'\n') == live_route, 'upstream replay route changed')
        imr_hash = hashlib.sha256(archived_route).hexdigest()
    shaders = upstream_digests(directory) if upstream_taa else shader_digests(directory) if overlay_taa else None
    if upstream_taa:
        taa_profile_hash = series.digest(directory / 'profile-taa.ltx')
    runs, common, build, adapter, previous_end = {}, None, None, None, None
    historical_exclusions = set()
    missing_pacing = []
    for run_id in order:
        folder = directory / run_id
        meta = json.loads((folder / 'run.json').read_text(encoding='utf-8-sig'), object_pairs_hook=series.unique_json)
        series.require(isinstance(meta, dict) and meta.get('sampled_memory', False) is False, 'exclude memory sampling from timing')
        series.require(isinstance(meta, dict) and meta.get('id') == run_id, f'{run_id}: invalid id')
        series.require(type(meta.get('exit')) is int and meta['exit'] == 0, f'{run_id}: invalid exit')
        series.require(meta.get('pressure') in (None, ''), f'{run_id}: unexpected pressure')
        series.require(isinstance(meta.get('revision'), str) and series.REV.fullmatch(meta['revision']), f'{run_id}: invalid revision')
        for field in ('exe_sha256', 'profile_sha256', 'save_sha256', 'imr_sha256', 'content_sha256', 'csv_sha256', 'log_sha256'):
            series.require(isinstance(meta.get(field), str) and series.HEX.fullmatch(meta[field]), f'{run_id}: invalid {field}')
        identity = tuple(meta[k].lower() for k in ('profile_sha256', 'save_sha256', 'imr_sha256', 'content_sha256'))
        if common is None:
            common = identity
        series.require(identity == common, f'{run_id}: input identity mismatch')
        current = (meta['revision'].lower(), meta['exe_sha256'].lower())
        if build is None:
            build = current
        series.require(current == build, f'{run_id}: executable or revision mismatch')
        start, end = series.timestamp(meta.get('started')), series.timestamp(meta.get('ended'))
        series.require(start < end and (previous_end is None or start >= previous_end), f'{run_id}: runs overlap or are out of order')
        previous_end = end
        series.require(meta.get('args') in allowed_args[run_id[-1]], f'{run_id}: incorrect args')
        if matched_taa:
            expected = shaders
            if overlay_taa:
                expected = shaders['stock' if run_id[-1] == 's' else 'precise']
            else:
                series.require(identity[2] == imr_hash, f'{run_id}: replay input hash mismatch')
                series.require(identity[0] == taa_profile_hash, f'{run_id}: TAA profile hash mismatch')
            claimed = meta.get('shaders')
            series.require(isinstance(claimed, dict) and set(claimed) == set(expected), f'{run_id}: invalid shaders object')
            for slot in expected:
                series.require(isinstance(claimed[slot], str) and series.HEX.fullmatch(claimed[slot]), f'{run_id}: invalid shaders.{slot}')
                series.require(claimed[slot].lower() == expected[slot], f'{run_id}: shaders.{slot} hash mismatch')
        name = meta.get('csv')
        series.require(isinstance(name, str) and name not in ('', '.', '..', 'game.log', 'run.json') and ntpath.basename(name) == name and '/' not in name and ':' not in name, f'{run_id}: invalid CSV basename')
        measured = replay_timing.is_timing_path(name) or 'replay_csv' in meta
        series.require(not measured or replay_timing.is_timing_path(name), f'{run_id}: measured csv must be .timing.csv')
        series.require(not upstream_taa or measured, f'{run_id}: upstream TAA requires measured timing')
        replay_name = meta.get('replay_csv') if measured else None
        if measured:
            series.require(isinstance(replay_name, str) and replay_timing.is_replay_path(replay_name) and
                           ntpath.basename(replay_name) == replay_name and '/' not in replay_name and ':' not in replay_name,
                           f'{run_id}: invalid replay CSV basename')
            series.require(isinstance(meta.get('replay_csv_sha256'), str) and series.HEX.fullmatch(meta['replay_csv_sha256']),
                           f'{run_id}: invalid replay_csv_sha256')
        log, csv_path = folder / 'game.log', folder / name
        replay_path = folder / replay_name if measured else None
        series.require(series.digest(log) == meta['log_sha256'].lower() and series.digest(csv_path) == meta['csv_sha256'].lower(), f'{run_id}: file hash mismatch')
        if measured:
            series.require(series.digest(replay_path) == meta['replay_csv_sha256'].lower(), f'{run_id}: replay CSV hash mismatch')
        lines = log.read_bytes().decode('utf-8-sig').splitlines()
        triple = markers(run_id, lines, matched_taa)
        if adapter is None:
            adapter = triple
        series.require(triple == adapter, f'{run_id}: adapter vendor, device or size changed')
        if measured:
            paths = [m.group(1) for line in lines if (m := series.TIMING_PATH.search(line))]
            replay_paths = [m.group(1) for line in lines if (m := series.REPLAY_PATH.search(line))]
            series.require(len(paths) == 1 and len(replay_paths) == 1 and
                           ntpath.basename(paths[0]).lower() == name.lower() and
                           ntpath.basename(replay_paths[0]).lower() == replay_name.lower(),
                           f'{run_id}: logged CSV basename mismatch')
        else:
            paths = [m.group(1) for line in lines if (m := series.LOG_PATH.search(line))]
            series.require(len(paths) == 1 and ntpath.basename(paths[0]).lower() == name.lower(), f'{run_id}: logged CSV basename mismatch')
        if segment is None:
            if measured:
                run = replay_timing.load_run(log, csv_path, replay_path, expected_fixed_dt=0.01,
                                             allow_historical=allow_historical)
                runs[run_id] = stats(replay_timing.stationary_times(run, matched=True, require_zoomed=True))
            else:
                runs[run_id] = stats(legacy.validate(log, csv_path))
        else:
            if not upstream_taa:
                series.require(identity[2] in HISTORICAL_MOTION_SHA256, 'historical movement input changed')
            if measured:
                series.require(replay_path == replay_timing.replay_path_for(csv_path) and
                               series.digest(replay_path) == meta.get('motion_sha256', meta['replay_csv_sha256']),
                               'motion archive changed')
                result = movement.validate(log, csv_path, allow_historical=allow_historical)
                run = result.run
                runs[run_id] = stats(result[segment], 400)
            else:
                series.require(name.endswith('.bench.csv') and series.digest(folder / name.replace('.bench.csv', '.csv')) == meta.get('motion_sha256'), 'motion archive changed')
                runs[run_id] = stats(movement.validate(log, csv_path)[segment], 400)
        if measured:
            historical_exclusions.update(run['historical_exclusions'])
            if run['log']['pacing'] is None:
                missing_pacing.append(run_id)
    blocks = []
    for number in range(1, 6):
        a, b, r = (runs[f'{number}{arm}'] for arm in 'abr')
        block = {'block': number,
                 'B-A': {metric: b[metric] - a[metric] for metric in METRICS},
                 'R-M': {metric: r[metric] - (a[metric] + b[metric]) / 2 for metric in METRICS}}
        if overlay_taa:
            s = runs[f'{number}s']
            block['S-M'] = {metric: s[metric] - (a[metric] + b[metric]) / 2 for metric in METRICS}
        blocks.append(block)
    names = ('B-A', 'R-M', 'S-M') if overlay_taa else ('B-A', 'R-M')
    summary = {name: {metric: {'median': statistics.median(v), 'min': min(v), 'max': max(v)} for metric in METRICS if (v := [block[name][metric] for block in blocks])} for name in names}
    controls = [runs[f'{n}{arm}']['p95_ms'] for n in range(1, 6) for arm in 'ab']
    control = statistics.median(controls)
    report = {'qualified': True, 'matched_taa': matched_taa, 'order': order, 'identity': dict(zip(('profile_sha256', 'save_sha256', 'imr_sha256', 'content_sha256'), common)),
              'build': dict(zip(('revision', 'exe_sha256'), build)), 'adapter': dict(zip(('vendor', 'device', 'size'), adapter)),
              'runs': {k: v for k, v in runs.items() if k not in warmups}, 'blocks': blocks, 'summary': summary,
              'control': {'runs': 10, 'median_p95_ms': control, 'stretch_p95_ms': .9 * control},
              'noise_reference': 'B-A compares the two R4 controls per block; compare the R-M spread with it; descriptive only.'}
    if overlay_taa:
        stock = {metric: {'median': statistics.median(v), 'min': min(v), 'max': max(v)} for metric in METRICS if (v := [runs[f'{n}s'][metric] for n in range(1, 6)])}
        overlay = {metric: {'median': statistics.median(v), 'min': min(v), 'max': max(v)} for metric in METRICS if (v := [(runs[f'{n}a'][metric] + runs[f'{n}b'][metric]) / 2 for n in range(1, 6)])}
        report['stock_vs_overlay'] = {'stock': stock, 'overlay_mean': overlay, 'S-M': summary['S-M'],
                                      'note': 'S-M compares the stock-R4 run per block with mean(A,B); compare the S-M spread with the B-A noise reference; descriptive only.'}
    if upstream_taa:
        report['upstream_reticle_sha256'] = shaders
    if segment is not None:
        report["segment"] = segment
    if historical_exclusions:
        report['qualification_scope'] = 'measured timing; fork-only PiP metrics excluded'
        if missing_pacing:
            report['qualification_scope'] = 'historical .timing.csv archive without complete pacing evidence'
            report['missing_pacing_runs'] = missing_pacing
        report['historical_exclusions'] = sorted(historical_exclusions)
    else:
        report['qualification_scope'] = 'historical .bench.csv archive; not measured .timing.csv'
        report['historical_exclusions'] = ['measured .timing.csv validation is not applicable to this archive']
    return report


# Entry point: analyses the pair directory (--matched-taa for upstream TAA).
def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--matched-taa', action='store_true', help='validate upstream TAA or a historical stock/overlay TAA archive')
    parser.add_argument('--segment', choices=['off', 'zoom', 'walk'])
    parser.add_argument('--allow-historical', action='store_true',
                        help='validate older .timing.csv archives without pacing evidence')
    args = parser.parse_args(argv)
    try:
        report = analyze(args.directory, args.matched_taa, args.segment, allow_historical=args.allow_historical)
        print(json.dumps(report, indent=2, allow_nan=False))
        return 0
    except (OSError, UnicodeError, csv.Error, ValueError, KeyError, TypeError) as exc:
        print(json.dumps({'qualified': False, 'error': str(exc)}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
