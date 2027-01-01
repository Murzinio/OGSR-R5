# Build HTML replay-comparison reports (injected-input, camera and zoom plots,
# marker frame strips, side-by-side video) from immersion replay captures;
# a suite folder links one report per scenario. Callers: selftest/generate.py
# makes the synthetic captures, selftest/test_analyze.py checks this module.
import argparse, csv, html, json, os, re, subprocess, sys
from pathlib import Path
from urllib.parse import quote

# Run one ffmpeg command, failing on a nonzero exit.
def run(args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)

# Float value of one CSV field, or None when absent or unparseable.
def number(row, key):
    try: return float(row[key])
    except (ValueError, KeyError, TypeError): return None

# Load one capture: replay rows, flash frame (two adjacent YAVG>=230 frames) and markers.
def load(path):
    path = Path(path)
    files = [p for p in path.glob('*.csv') if not p.name.lower().endswith(('.route.csv', '.bench.csv', '.timing.csv'))]
    if len(files) != 1: raise ValueError(f'{path}: expected exactly one replay CSV')
    with files[0].open(encoding='utf-8-sig', newline='') as f: rows = list(csv.DictReader(f))
    if not rows or 't_ms' not in rows[0]: raise ValueError(f'{files[0]}: empty or invalid CSV')
    meta = json.loads((path/'meta.json').read_text(encoding='utf-8-sig')) if (path/'meta.json').exists() else {}
    result = subprocess.run(['ffmpeg','-hide_banner','-i',str(path/'video.mp4'),'-vf','signalstats,metadata=print','-an','-f','null','-'], capture_output=True, text=True, check=True)
    frames = []
    for match in re.finditer(r'frame:\s*\d+\s+pts:\s*\d+\s+pts_time:([\d.]+).*?lavfi.signalstats.YAVG=([\d.]+)', result.stderr, re.S):
        frames.append((float(match.group(1)),float(match.group(2))))
    # Require two adjacent bright frames to avoid ordinary brief highlights.
    runs = []
    start = None
    for i in range(len(frames) + 1):
        if i < len(frames) and frames[i][1] >= 230:
            if start is None: start = i
        elif start is not None:
            if i - start >= 2: runs.append((sum(v for _, v in frames[start:i]) / (i-start), start))
            start = None
    if not runs: raise ValueError(f'{path}: no consecutive bright flash frames found')
    _, flash_index = max(runs, key=lambda r: (r[0], -r[1]))
    flash = frames[flash_index][0]
    return {'path':path,'rows':rows,'label':str(meta.get('label',path.name)),'flash':flash,'flash_index':flash_index,'last_frame':frames[-1][0],'markers':[(r['marker'],float(r['t_ms'])) for r in rows if r.get('marker') and r['marker'] != 'flash']}

# HTML-escape one report value.
def esc(s): return html.escape(str(s))
# Escape one value for an ffmpeg drawtext filter argument.
def fftext(s): return s.replace('\\','\\\\').replace(':','\\:').replace("'", "\\'").replace('%','\\%')

# One SVG plot section (input, camera or zoom) for the compared runs.
def plot(runs, keys, title):
    width,height=1000,220; left,right,top,bottom=65,15,25,30
    end=max(float(x['rows'][-1]['t_ms']) for x in runs) or 1
    vals=[abs(v) for x in runs for row in x['rows'] for key in keys if (v:=number(row,key)) is not None]
    scale=max(vals, default=0) or 1
    # X pixel of one time value in the plot.
    def px(t): return left+(width-left-right)*t/end
    # Y pixel of one signed value in the plot (zero centred).
    def py(v): return top+(height-top-bottom)*(1-v/scale)/2
    out=[f'<svg viewBox="0 0 {width} {height}" role="img" aria-label="{esc(title)}"><rect class="plotbg" width="{width}" height="{height}"/>']
    out.append(f'<path d="M {left} {py(0)} H {width-right}" stroke="#888"/>')
    colors=['#006cc8','#e4502b','#168450','#a232ad','#b07300','#008c92']
    for ri,x in enumerate(runs):
        for ki,key in enumerate(keys):
            points=' '.join(f'{px(float(r["t_ms"])):.1f},{py(v):.1f}' for r in x['rows'] if (v:=number(r,key)) is not None)
            dash = 'stroke-dasharray="5,3"' if ri else ''
            if points: out.append(f'<polyline points="{points}" fill="none" stroke="{colors[ki%len(colors)]}" stroke-width="1.5" {dash}/>')
        for name,t in x['markers']:
            out.append(f'<path d="M {px(t):.1f} {top} V {height-bottom}" stroke="#888" stroke-dasharray="2,4"/><text x="{px(t)+2:.1f}" y="{top+10+ri*13}" font-size="10">{esc(name)}</text>')
    out.append(f'<text x="3" y="{top+10}" font-size="11">{scale:.3g}</text><text x="3" y="{height-bottom}" font-size="11">{-scale:.3g}</text><text x="{left}" y="{height-5}" font-size="11">0 ms</text><text x="{width-100}" y="{height-5}" font-size="11">{end:.0f} ms</text></svg>')
    legend=' · '.join(f'<span style="color:{colors[i%len(colors)]}">{esc(k)}</span>' for i,k in enumerate(keys))
    return f'<h3>{esc(title)}</h3><div>{legend}; solid A, dashed B</div>'+''.join(out)

def analyze_pair(pa, pb, out):
    """Write a report, marker strips and paired video for one scenario."""
    arial = Path(os.environ.get('WINDIR', 'C:/Windows')) / 'Fonts' / 'arial.ttf'
    font = fftext(str(arial).replace(chr(92), '/'))
    runs = [load(pa)] + ([load(pb)] if pb else [])
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    if len(runs)==2:
        duration=min(float(x['rows'][-1]['t_ms']) for x in runs)/1000
        filters=[]
        for i,x in enumerate(runs):
            filters.append(f"[{i}:v]trim=start={x['flash']}:duration={duration},setpts=PTS-STARTPTS,drawtext=fontfile='{font}':text='{fftext(x['label'])}':x=10:y=10:fontsize=24:fontcolor=white:box=1:boxcolor=black@0.6[v{i}]")
        filters.append('[v0][v1]hstack=inputs=2[v]')
        run(['ffmpeg','-y','-loglevel','error','-i',str(runs[0]['path']/'video.mp4'),'-i',str(runs[1]['path']/'video.mp4'),'-filter_complex',';'.join(filters),'-map','[v]','-c:v','libx264','-pix_fmt','yuv420p',str(out/'side_by_side.mp4')])
        run(['ffmpeg','-y','-loglevel','error','-i',str(out/'side_by_side.mp4'),'-vf','setpts=4*PTS','-an','-c:v','libx264','-pix_fmt','yuv420p',str(out/'side_by_side_slow.mp4')])
    markers=list(dict.fromkeys(name for x in runs for name,_ in x['markers']))
    for name in markers:
        inputs=[]; filters=[]; indices=[]
        for x in runs:
            t=next((t for n,t in x['markers'] if n==name),None)
            if t is None: continue
            for offset in (0,50,100,150,250,400,700):
                seek = max(0, x['flash']+(t+offset)/1000)
                if seek > x['last_frame']: continue
                inputs += ['-ss',str(seek),'-i',str(x['path']/'video.mp4')]
                idx=len(indices); indices.append(idx); filters.append(f'[{idx}:v]scale=320:-2,setsar=1,drawtext=fontfile=\'{font}\':text=\'{fftext(x["label"])} +{offset}ms\':x=4:y=4:fontsize=14:fontcolor=white:box=1:boxcolor=black@0.6[f{idx}]')
        if indices:
            if len(indices) == 1: filters.append('[f0]null[v]')
            else: filters.append(''.join(f'[f{i}]' for i in indices)+f'xstack=inputs={len(indices)}:layout='+ '|'.join(f'{"+".join(["w0"] * (i % 7)) or "0"}_{"+".join(["h0"] * (i // 7)) or "0"}' for i in indices)+'[v]')
            safe=re.sub(r'[^A-Za-z0-9_.-]','_',name)
            run(['ffmpeg','-y','-loglevel','error',*inputs,'-filter_complex',';'.join(filters),'-map','[v]','-frames:v','1',str(out/f'strip_{safe}.png')])
    sections = [
        plot(runs, ['in_dx', 'in_dy'], 'Injected mouse counts'),
        plot(runs, ['cam_yaw', 'cam_pitch'], 'Camera angles (radians)'),
        plot(runs, ['zoom'], 'Weapon zoom progress'),
    ]
    document = (
        '<!doctype html><meta charset="utf-8"><title>Replay comparison</title>'
        '<style>:root{color-scheme:light dark}body{font:14px system-ui;max-width:1200px;margin:auto;padding:1em}'
        'svg{width:100%;height:auto}.plotbg{fill:#fff}svg text{fill:#222}</style>'
        '<h1>Replay comparison</h1><p>CSV time starts at the first flash.</p>'
        + ''.join(sections)
    )
    (out / 'report.html').write_text(document, encoding='utf-8')
    print('Flash offsets:', ', '.join(f'{x["label"]}: frame {x["flash_index"]}, {x["flash"]:.3f}s' for x in runs))


def scenario_dirs(path):
    """Subfolders (one per scenario) when `path` is a suite folder rather than a single run folder."""
    path=Path(path)
    if (path/'video.mp4').exists() or not path.is_dir(): return {}
    return {d.name:d for d in sorted(path.iterdir()) if (d/'video.mp4').exists()}

# CLI: compare one pair or two suites of captures; write reports and index.
def main():
    parser = argparse.ArgumentParser(description='Compare replay captures or suites of matching scenario folders.')
    parser.add_argument('a')
    parser.add_argument('b', nargs='?')
    parser.add_argument('--out', required=True)
    args = parser.parse_args()
    out = Path(args.out)
    suite = scenario_dirs(args.a)
    if not suite:
        analyze_pair(args.a, args.b, out)
        return

    other = scenario_dirs(args.b) if args.b else {}
    names = [name for name in suite if not args.b or name in other]
    if not names:
        raise ValueError(f'{args.a}: no scenario folders in common with {args.b}')
    parts = []
    for name in names:
        analyze_pair(suite[name], other.get(name), out / name)
        href = esc(quote(name, safe=''))
        parts.append(f'<li><a href="{href}/report.html">{esc(name)}</a></li>')
    if args.b:
        for name in sorted(suite.keys() - other.keys()):
            parts.append(f'<li>{esc(name)} exists only in A</li>')
        for name in sorted(other.keys() - suite.keys()):
            parts.append(f'<li>{esc(name)} exists only in B</li>')
    (out / 'index.html').write_text(
        '<!doctype html><meta charset="utf-8"><title>Replay suite</title>'
        '<h1>Replay suite</h1><ul>' + ''.join(parts) + '</ul>',
        encoding='utf-8',
    )


if __name__=='__main__':
    try: main()
    except (ValueError, OSError, subprocess.CalledProcessError) as e: print(e,file=sys.stderr); sys.exit(1)
