"""Summarize independently attributed source and displayed events; no capture performed."""
import argparse
import csv
import json
import math
import statistics
from collections import Counter
from pathlib import Path

HEADER = ['time_ns', 'stream', 'kind']
KINDS = {'source': {'source'}, 'display': {'original', 'generated', 'unknown'}}
MAX_ROWS = 1_000_000
MAX_BYTES = 64 * 1024 * 1024


def summarize(rows, start, end):
    if not (0 <= start < end < 1 << 64):
        raise ValueError('invalid clock window')
    last = {}
    stamps = {k: [] for k in KINDS}
    counts = Counter()
    for i, row in enumerate(rows, 1):
        if i > MAX_ROWS or len(row) != len(HEADER):
            raise ValueError('too many events or invalid row shape')
        ts, stream, kind = row
        if stream not in KINDS or kind not in KINDS[stream]:
            raise ValueError('unknown stream or frame kind')
        if not ts.isascii() or not ts.isdecimal() or len(ts) > 20 or int(ts) >= 1 << 64:
            raise ValueError('invalid integer timestamp')
        t = int(ts)
        if t <= last.get(stream, -1):
            raise ValueError('duplicate or reversed timestamp in ' + stream)
        last[stream] = t
        if start <= t < end:
            stamps[stream].append(t)
            counts[kind] += 1

    def describe(times):
        # Gaps use consecutive events entirely inside the requested window.
        # Rate uses the same wall-clock window for both streams.
        ms = sorted((b-a)/1e6 for a, b in zip(times, times[1:]))
        return {'count': len(times), 'hz': len(times)*1e9/(end-start) if times else None,
                'intervals':len(ms),
                'median_interval_ms':statistics.median(ms) if ms else None,
                'p99_interval_ms':ms[math.ceil(len(ms)*.99)-1] if len(ms)>=100 else None}

    return {'window_ns':end-start, 'source':describe(stamps['source']),
            'display':describe(stamps['display']),
            'display_frame_counts':{k:counts[k] for k in sorted(KINDS['display'])},
            'capture_completeness_verified':False, 'latency_measured':False}


def read(path, start, end):
    if path.stat().st_size > MAX_BYTES:
        raise ValueError('oversized input')
    with path.open(encoding='utf-8-sig', newline='') as f:
        rows=csv.reader(f, strict=True)
        if next(rows, None) != HEADER:
            raise ValueError('expected normalized CSV header time_ns,stream,kind')
        return summarize(rows, start, end)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('csv',type=Path)
    p.add_argument('--start-ns',type=int,required=True)
    p.add_argument('--end-ns',type=int,required=True)
    a=p.parse_args()
    try:
        print(json.dumps(read(a.csv,a.start_ns,a.end_ns),allow_nan=False,indent=2))
    except (OSError, ValueError, csv.Error) as exc:
        p.error(str(exc))
