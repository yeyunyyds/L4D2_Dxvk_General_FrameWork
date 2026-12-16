"""Compare two matched cadence trials; metadata assertions are not independent proof."""
import argparse
import csv
import hashlib
import io
import json
import re
from pathlib import Path
from ldgf_cadence import HEADER, MAX_BYTES, summarize

KEYS=('scene', 'gpu_driver', 'resolution', 'refresh', 'display_mode', 'frame_cap',
      'vrr', 'settings_sha256', 'renderer_sha256', 'capture_method')

def sha(value):
    return isinstance(value,str) and re.fullmatch('[0-9a-f]{64}', value)

def describe(csv_path, metadata):
    if not sha(metadata.get('events_sha256')):
        raise ValueError('missing trace fingerprint')
    with csv_path.open('rb') as f:
        data=f.read(MAX_BYTES+1)
    if len(data)>MAX_BYTES:
        raise ValueError('oversized trace')
    if hashlib.sha256(data).hexdigest()!=metadata['events_sha256']:
        raise ValueError('trace fingerprint mismatch')
    if any(metadata.get(k) is not True for k in ('display_owner_verified','capture_loss_checked','fixed_scene_window')):
        raise ValueError('missing capture preflight evidence')
    if type(metadata.get('lost_events')) is not int or metadata['lost_events']!=0:
        raise ValueError('trace loss not excluded')
    start,end=metadata.get('start_ns'),metadata.get('end_ns')
    if type(start) is not int or type(end) is not int:
        raise ValueError('missing integer window bounds')
    events=csv.reader(io.StringIO(data.decode('utf-8-sig'),newline=''), strict=True)
    if next(events,None)!=HEADER:
        raise ValueError('invalid cadence CSV header')
    out=summarize(events,start,end)
    if any(out[stream]['p99_interval_ms'] is None for stream in ('source','display')):
        raise ValueError('insufficient source or display intervals for p99')
    return out

def compare(off_path, off, on_path, on):
    if off.get('fg_enabled') is not False or on.get('fg_enabled') is not True:
        raise ValueError('expected one FG-disabled and one FG-enabled trial')
    if off.get('events_sha256')==on.get('events_sha256'):
        raise ValueError('same trace supplied twice')
    for k in KEYS:
        a,b=off.get(k),on.get(k)
        if not isinstance(a,str) or not a or a.strip().lower() in ('unknown','n/a') or a!=b:
            raise ValueError('missing or mismatched '+k)
    for k in ('settings_sha256','renderer_sha256'):
        if not sha(off[k]):
            raise ValueError('invalid '+k)
    baseline,candidate=describe(off_path,off),describe(on_path,on)
    if baseline['window_ns']!=candidate['window_ns']:
        raise ValueError('unequal intervals')
    if baseline['display_frame_counts']['generated']:
        raise ValueError('FG-off trial contains generation labels')
    deltas={stream:{k:candidate[stream][k]-baseline[stream][k]
                    for k in ('hz','p99_interval_ms')} for stream in ('source','display')}
    return dict(off=baseline,on=candidate,on_minus_off=deltas,
                matching_metadata_declared=True, automated_verdict=None)

def load(path):
    with path.open('rb') as f:
        data=f.read(32769)
    if len(data)>32768:raise ValueError('oversized metadata')
    box=json.loads(data)
    if not isinstance(box,dict):raise ValueError('metadata must be an object')
    return box

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('off-csv','off-json','on-csv','on-json'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args()
    try:
        print(json.dumps(compare(a.off_csv,load(a.off_json),a.on_csv,load(a.on_json)),
                         allow_nan=False,indent=2))
    except (OSError,ValueError,csv.Error) as exc:
        p.error(str(exc))
