# Synthetic A/B replay fixtures for the immersion selftest: per-label 4 s videos (moving red box, white flash at frames 30-36) with 180-row run.csv input/camera rows (yaw burst scaled 1 for A, 0.8 for B) and meta.json, consumed by analyze.py through selftest/test_analyze.py.
import csv, json, math, subprocess
from pathlib import Path
root=Path(__file__).parent
for label,scale in [('A',1),('B',0.8)]:
    d=root/label; d.mkdir(exist_ok=True)
    subprocess.run(['ffmpeg','-y','-loglevel','error','-f','lavfi','-i',"color=black:s=320x180:r=60:d=4,drawbox=x=mod(t*60\\,280):y=80:w=40:h=30:color=red:t=fill,drawbox=x=0:y=0:w=iw:h=ih:color=white:t=fill:enable='between(n,30,36)'",'-c:v','libx264','-pix_fmt','yuv420p',str(d/'video.mp4')],check=True)
    fields = ['frame', 't_ms', 'dt', 'zoom', 'in_dx', 'in_dy', 'cam_yaw', 'cam_pitch', 'actions', 'marker']
    with (d/'run.csv').open('w',newline='',encoding='utf-8') as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader()
        for i in range(180):
            t=i/60; value=scale*math.exp(-max(t-.5,0)*3)*math.sin(max(t-.5,0)*12) if t>=.5 else 0
            row=dict(frame=i,t_ms=t*1000,dt=1/60,zoom=0,in_dx=3 if 30<=i<40 else 0,in_dy=0,cam_yaw=value,cam_pitch=0,actions='',marker='flash' if i<7 else ('flick' if i==30 else ''))
            w.writerow(row)
    (d/'meta.json').write_text(json.dumps({'label':label}),encoding='utf-8')
