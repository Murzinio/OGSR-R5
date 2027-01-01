"""Validate R5TIME engine timeline rows against the R4 stationary window."""
import argparse
import csv
import json
import math
import re
import statistics
import sys
from pathlib import Path

# Dispatches yard/still evidence summaries to CSV (via engine_evidence.summarize per kind).
import replay_timing

DECIMAL = re.compile(r'[0-9]+\Z')
ALIGN_RE = re.compile(r'R4ALIGN start ([0-9]+)\Z')
BEGIN_RE = re.compile(r'R5TIME begin ([0-9]+)\Z')
ROW_RE = re.compile(r'R5TIME row ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+) ([0-9]+)\Z')
END_RE = re.compile(r'R5TIME end 256\Z')


# Raises ValueError with the message when the condition does not hold.
def require(condition, message):
    if not condition:
        raise ValueError(message)


# Validates exactly 256 finite non-negative samples; returns their summary statistics.
def stats(values):
    require(len(values) == 256, 'expected 256 samples')
    require(all(type(v) in (int, float) and math.isfinite(v) and v >= 0 for v in values), 'invalid sample')
    ordered = sorted(values)
    out = {'mean_ms': statistics.mean(values)}
    for p in (50, 95, 99):
        out[f'p{p}_ms'] = ordered[math.ceil(p * len(ordered) / 100) - 1]
    return out


# Parses a canonical unsigned-64 decimal; raises ValueError otherwise.
def parse_u64(text, what):
    require(bool(text) and DECIMAL.fullmatch(text), f'invalid {what}')
    return int(text)


# Analyses one engine log plus CSV into the timeline report; raises ValueError on bad input.
def analyze(log_path, csv_path):
    log_path, csv_path = Path(log_path), Path(csv_path)
    lines = log_path.read_bytes().decode('utf-8-sig').splitlines()

    align = [line[line.index('R4ALIGN'):].strip() for line in lines if 'R4ALIGN' in line]
    require(len(align) == 1, 'expected exactly one R4ALIGN record')
    match = ALIGN_RE.fullmatch(align[0])
    require(match, 'malformed R4ALIGN record')
    align_frame = int(match.group(1))

    if replay_timing.is_timing_path(csv_path):
        run = replay_timing.load_run(log_path, csv_path, expected_fixed_dt=0.01)
        segment = replay_timing.stationary_rows(run, require_zoomed=True)
        require(int(segment[0]['engine_frame']) == align_frame,
                'R4ALIGN does not match the still segment')
        timed = segment[64:320]
        require([row['play_frame'] for row in timed] == list(map(str, range(314, 570))),
                'timed play frames must be 314..569')
    else:
        with open(csv_path, encoding='utf-8-sig', newline='') as stream:
            reader = csv.DictReader(stream, strict=True)
            require(reader.fieldnames and len(reader.fieldnames) == len(set(reader.fieldnames)), 'invalid CSV header')
            require({'play_frame', 'engine_frame', 'seg_name', 'counted', 'frame_ms'} <= set(reader.fieldnames), 'missing CSV columns')
            rows = list(reader)
        require(rows, 'empty CSV')
        timed = [row for row in rows if row.get('play_frame') in {str(i) for i in range(314, 570)}]
        require([row['play_frame'] for row in timed] == list(map(str, range(314, 570))), 'timed play frames must be 314..569')
        require(all(row['seg_name'] == 'still' and row['counted'] == '1' for row in timed), 'timed rows must be still counted=1')
    engine_frames = [parse_u64(row['engine_frame'], 'engine_frame') for row in timed]
    require(all(b == a + 1 for a, b in zip(engine_frames, engine_frames[1:])), 'engine_frame not consecutive')
    frame_ms = []
    for row in timed:
        try:
            value = float(row['frame_ms'])
        except ValueError as exc:
            raise ValueError('invalid frame_ms') from exc
        require(math.isfinite(value) and value > 0, 'invalid frame_ms')
        frame_ms.append(value)

    if any('R5TIME error' in line for line in lines):
        raise ValueError('R5TIME error')
    records = [line[line.index('R5TIME'):].strip() for line in lines if 'R5TIME' in line]
    require(len(records) == 258, 'R5TIME must hold begin + 256 rows + end')
    begin = BEGIN_RE.fullmatch(records[0])
    require(begin, 'malformed R5TIME begin')
    qpc_freq = int(begin.group(1))
    require(qpc_freq > 0, 'zero QPC frequency')
    require(END_RE.fullmatch(records[-1]), 'malformed R5TIME end')
    parsed = []
    for i, record in enumerate(records[1:-1]):
        match = ROW_RE.fullmatch(record)
        require(match, f'malformed R5TIME row {i}')
        parsed.append(tuple(map(int, match.groups())))
    require([p[0] for p in parsed] == [align_frame + 64 + i for i in range(256)], 'wrong aligned frame offsets 64..319')
    require([p[0] for p in parsed] == engine_frames, 'R5TIME frames must match timed engine_frame')

    submit, wait, gap, present, total, scene = [], [], [], [], [], []
    prev_cpu_end, prev_gpu_end = None, None
    for i, (frame, cpu_begin, before_wait, after_wait, before_present, after_present, gpu_freq, gpu_start, gpu_end) in enumerate(parsed):
        require(gpu_freq > 0, f'row {i}: zero GPU frequency')
        require(cpu_begin <= before_wait <= after_wait <= before_present <= after_present, f'row {i}: CPU ticks out of order')
        require(gpu_start <= gpu_end, f'row {i}: GPU ticks out of order')
        require(after_present - cpu_begin > 0, f'row {i}: zero CPU total')
        require(gpu_end - gpu_start > 0, f'row {i}: zero GPU scene')
        if prev_cpu_end is not None:
            require(prev_cpu_end <= cpu_begin, f'row {i}: CPU overlap')
            require(prev_gpu_end <= gpu_start, f'row {i}: GPU overlap')
        prev_cpu_end, prev_gpu_end = after_present, gpu_end
        submit.append((before_wait - cpu_begin) * 1000 / qpc_freq)
        wait.append((after_wait - before_wait) * 1000 / qpc_freq)
        gap.append((before_present - after_wait) * 1000 / qpc_freq)
        present.append((after_present - before_present) * 1000 / qpc_freq)
        total.append((after_present - cpu_begin) * 1000 / qpc_freq)
        scene.append((gpu_end - gpu_start) * 1000 / gpu_freq)

    return {
        'qualified': True,
        'qualification_scope': ('measured timing and R5TIME capture; fork-only PiP metrics excluded'
                                if replay_timing.is_timing_path(csv_path) else
                                'historical .bench.csv archive; not measured .timing.csv'),
        'historical_exclusions': (list(replay_timing.HISTORICAL_EXCLUSIONS)
                                  if replay_timing.is_timing_path(csv_path) else
                                  ['measured .timing.csv validation is not applicable to this archive']),
        'align_frame': align_frame,
        'qpc_frequency_hz': qpc_freq,
        'frames': 256,
        'metrics': {
            'cpu_begin_before_wait_ms': stats(submit),
            'swap_wait_ms': stats(wait),
            'after_wait_before_present_ms': stats(gap),
            'present_ms': stats(present),
            'cpu_total_ms': stats(total),
            'gpu_scene_ms': stats(scene),
            'frame_ms': stats(frame_ms),
        },
    }


# Entry point: analyses the log and CSV and prints the timeline report.
def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log', type=Path)
    cli.add_argument('csv', type=Path)
    args = cli.parse_args(argv)
    try:
        print(json.dumps(analyze(args.log, args.csv), indent=2, allow_nan=False))
        return 0
    except (OSError, UnicodeError, csv.Error, ValueError, KeyError) as exc:
        print(json.dumps({'qualified': False, 'error': str(exc)}))
        return 1


if __name__ == '__main__':
    sys.exit(main())
