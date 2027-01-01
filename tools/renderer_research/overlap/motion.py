"""Compare two ordered static-draw captures across a camera movement."""
import argparse
import json
from pathlib import Path
import re
import struct
import sys

import casters
import freeze
import r4_draw
import selection

MOTION = re.compile(r'(?<!\S)R4MOTION(?=\s|$)')


# Decodes big-endian binary32 hex words to a float tuple.
def values(bits):
    return tuple(struct.unpack('!f', bytes.fromhex(x))[0] for x in bits)


# Validates motion evidence against exactly four archives; duplicate
# or mixed markers are rejected.
def analyze(lines, archives, main_only=False):
    lines = list(lines)
    archives = list(archives)
    views = ('main',) if main_only else ('pip', 'main')
    view_count = len(views)
    if len(archives) != 2 * view_count:
        raise ValueError(f'expected {2 * view_count} archives')
    # Reject duplicate or mixed markers even on otherwise ignored log lines.
    patterns = (MOTION, freeze.MARKER, r4_draw.MARKER, casters.MARKER, freeze.LIGHT,
                freeze.LENS, freeze.LINK)
    for line in lines:
        if sum(len(p.findall(line)) for p in patterns) > 1:
            raise ValueError('multiple capture records on one line')
    motions = [(i, line[m.start():].split()) for i, line in enumerate(lines)
               if (m := MOTION.search(line))]
    freezes = [i for i, line in enumerate(lines) if freeze.MARKER.search(line)]
    draws = [i for i, line in enumerate(lines) if r4_draw.MARKER.search(line)
             and line[r4_draw.MARKER.search(line).start():].split()[1:2] == ['begin']]
    cast_ends = [i for i, line in enumerate(lines) if (m := casters.MARKER.search(line))
                 and line[m.start():].split()[1:2] == ['end']]
    if (len(motions) != 2 or len(freezes) != 2 * view_count or len(draws) != 2 or len(cast_ends) != 2
            or any(len(t) != 3 for _, t in motions)
            or motions[0][1][1] != 'begin' or motions[1][1][1] != 'end'):
        raise ValueError('missing or unexpected motion markers, freezes or draw ledgers')
    first, second = (r4_draw.number(t[2]) for _, t in motions)
    if first == r4_draw.MAX or second != first + 1:
        raise ValueError('motion frames must be consecutive')
    if not (motions[0][0] < freezes[0] <= freezes[view_count - 1] < draws[0]
            < cast_ends[0] < freezes[view_count] <= freezes[-1]
            < draws[1] < cast_ends[1] < motions[1][0]):
        raise ValueError('invalid motion capture order')
    # Split at the first freeze of the second frame.
    groups = [lines[:freezes[view_count]], lines[freezes[view_count]:]]
    results, slots = [], []
    for frame_index, group in enumerate(groups):
        local_freezes = [i for i, line in enumerate(group) if freeze.MARKER.search(line)]
        model = selection.reconstruct(group, 'legacy', main_only)
        selection.verify(model)
        if model['frame'] != (first, second)[frame_index]:
            raise ValueError('ledger frame differs from motion marker')
        frame_results, frame_slots = [], []
        for view_index, view in enumerate(views):
            selected = [line for i, line in enumerate(group)
                        if i not in local_freezes or i == local_freezes[view_index]]
            result = freeze.analyze(selected, archives[frame_index * view_count + view_index],
                                    pip=view == 'pip', main_only=main_only)
            row = next(r for r in model['original'] if r['scope'] == ['opaque', view, 'static'])
            frame_results.append(result)
            frame_slots.append(row['slots'][result['ordinal']])
        results.append(frame_results)
        slots.append(frame_slots)
    flat = [item for frame in results for item in frame]
    if len({item['ordinal'] for item in flat}) != 1:
        raise ValueError('freeze ordinals differ')
    geometry = ('base', 'start', 'count')
    if len({tuple(item['issue_args'][key] for key in geometry) for item in flat}) != 1:
        raise ValueError('geometry arguments differ')
    matrices = [[{name: values(bits) for name, bits in slot['matrices'].items()}
                 for slot in frame] for frame in slots]
    if any(m['W'] != matrices[0][0]['W'] for frame in matrices for m in frame):
        raise ValueError('static world matrix changed')
    if any(matrices[0][i]['V'] == matrices[1][i]['V'] for i in range(view_count)):
        raise ValueError('view matrix did not change in every captured view')
    comparisons = {}
    for i, view in enumerate(views):
        current = matrices[1][i]
        comparisons[view] = {
            'Wold_matches_prior_W': current['Wold'] == matrices[0][i]['W'],
            'Vold_matches_prior_V': current['Vold'] == matrices[0][i]['V'],
        }
        if not main_only:
            comparisons[view]['Pold_matches_prior_pip_P'] = current['Pold'] == matrices[0][0]['P']
        comparisons[view]['Pold_matches_prior_main_P'] = current['Pold'] == matrices[0][-1]['P']
    return {'frames': [first, second], 'ordinal': flat[0]['ordinal'],
            'draws': results, 'history': comparisons}


# CLI: validates one motion capture against its base archives.
def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log', type=Path)
    parser.add_argument('base', type=Path)
    args = parser.parse_args(argv)
    try:
        archives = [Path(str(args.base) + suffix).read_bytes()
                    for suffix in ('.0.pip', '.0.main', '.1.pip', '.1.main')]
        with args.log.open(encoding='utf-8') as stream:
            result = analyze(stream, archives)
        print(json.dumps(result, indent=2))
    except (OSError, UnicodeError, ValueError) as error:
        print(f'error: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
