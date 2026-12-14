"""Classify one exported C16 capture; does not attach to processes or launch a game.

Keep the pinned independent frame checker as check.py beside this script.
Exit 0 = pair-ready, 3 = valid but not a real comparable pair, 2 = invalid.
"""
import argparse
import json
from pathlib import Path
import sys

from check import KEY, STAGES, audit

FIELD_BUILD = 'dae51fb199c28064dff6201b53b1d7939a0aee8f'
ORIGINS = ('host-private-snapshot', 'synthetic')


def classify(path):
    if path.stat().st_size > 65536:
        raise ValueError('manifest too large for one C16 capture group')
    rows = [json.loads(x) for x in path.read_text(encoding='utf-8-sig').splitlines() if x.strip()]
    if len(rows) != 2 or not all(isinstance(r, dict) for r in rows):
        raise ValueError('expected exactly two stage receipts, including skipped stages')
    if {r.get('stage') for r in rows} != set(STAGES):
        raise ValueError('missing or duplicate stage')
    first, last = sorted(rows, key=lambda r: STAGES.index(r['stage']))
    if [first.get(k) for k in KEY] != [last.get(k) for k in KEY]:
        raise ValueError('cross-frame or cross-session receipts')
    origin = first.get('source')
    if origin not in ORIGINS or last.get('source') != origin:
        raise ValueError('unknown or mixed source provenance')
    if origin == 'host-private-snapshot' and first.get('build') != FIELD_BUILD:
        raise ValueError('unexpected capture component build for this field kit')
    status = first.get('present_result')
    if status not in ('success', 'failure') or last.get('present_result') != status:
        raise ValueError('missing or conflicting original Present status')
    if any(type(first.get(k)) is not int or first[k] <= 0 for k in
           ('device','generation','epoch','serial','stage_uid','present_uid','roi_id')):
        raise ValueError('invalid source identity')
    if first['stage_uid'] >= first['present_uid']:
        raise ValueError('stage must precede original Present')
    for r in (first, last):
        if r.get('skip_reason'):
            if r.get('raw') is not None or r.get('sha256') is not None:
                raise ValueError('skipped receipt references a pixel blob')
            continue
        capture_uid = r['stage_uid'] if r['stage'] == 'f7_hdr' else r['present_uid']
        if not (status == 'success' and r.get('resource_generation') == r['generation']
                and r.get('capture_event') == capture_uid
                and type(r.get('complete_event')) is int and r['complete_event'] >= r['present_uid']):
            raise ValueError('wrong generation or unconfirmed capture/completion')
    if first.get('raw') and last.get('raw') and (path.parent/first['raw']).resolve() == (path.parent/last['raw']).resolve():
        raise ValueError('two stages reference the same blob')
    checked = list(audit(path))
    if len(checked) != 1 or checked[0].get('identity') != 'paired':
        raise ValueError('independent checker rejected the frame identity')
    evidence = checked[0]
    count = 0
    for stage in STAGES:
        info = evidence['stages'][stage]
        if info.get('skip'):
            continue
        if info.get('encoding_error'):
            raise ValueError(stage + ': ' + info['encoding_error'])
        count += 1
    if status == 'failure':
        verdict = 'original-present-failed'
    elif count == 0:
        verdict = 'no-completed-region'
    elif count == 1:
        verdict = 'one-sided'
    elif evidence['space'] != 'comparable':
        verdict = 'two-blobs-not-spatially-comparable'
    elif origin == 'synthetic':
        verdict = 'synthetic-pair'
    else:
        verdict = 'pair-ready'
    return dict(verdict=verdict, verified_blobs=count, source_label=origin, details=evidence,
                game_tonemap_verified=False, hud_verified=False, generated_present_verified=False)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('manifest', type=Path)
    args = p.parse_args()
    try:
        result = classify(args.manifest)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        print(json.dumps(dict(verdict='invalid', reason=str(exc)), ensure_ascii=False))
        return 2
    print(json.dumps(result, ensure_ascii=False, allow_nan=False))
    return 0 if result['verdict'] == 'pair-ready' else 3


if __name__ == '__main__':
    sys.exit(main())
