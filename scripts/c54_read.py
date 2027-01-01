#!/usr/bin/env python3
"""Summarize a single C54 Host log without sharing paths, raw records or client data."""
import json
import sys
from pathlib import Path


def assess(text):
    lines=text.splitlines()
    if not lines or not lines[0].startswith('LDGF_C54_BOOT '):
        return {'state':'boot_missing'}
    if sum(line.startswith('LDGF_C54_BOOT ') for line in lines)!=1:
        return {'state':'multiple_sessions'}
    previous={}
    cadence='host_edges host_turns host_run host_peak_us host_breaks'.split()
    count=0
    last_timed={}
    monotone='attempts stages messages probes matching camera alpha_windows pose_pairs adjacent resets bad'.split()
    for line in lines[1:]:
        if not line.startswith('LDGF_C54 '):
            return {'state':'unexpected_record'}
        pairs=[part.split('=',1) for part in line.split()[1:]]
        if any(len(p)!=2 for p in pairs) or len(dict(pairs))!=len(pairs):
            return {'state':'malformed'}
        try:
            r={k:int(v) for k,v in pairs if k not in ('size','color','depth')}
            if any(k in r or k in previous for k in cadence):
                if any(r[k]<previous.get(k,0) for k in cadence):
                    return {'state':'counter_regression'}
                if (r['host_turns']>max(0,r['host_edges']-1) or r['host_run']>r['host_edges']
                    or r['host_run']>r['host_turns']+1 or r['host_peak_us']>250000):
                    return {'state':'inconsistent'}
            if r.get('mv_certified',0) or r['generated_present'] or r['hud_certified']:
                return {'state':'profile_mismatch'}
            if any(r[k]<previous.get(k,0) for k in monotone):
                return {'state':'counter_regression'}
            if (r['matching']>r['probes'] or r['camera']>r['stages'] or
                r['alpha_windows']>r['stages'] or r['adjacent']>r['pose_pairs'] or
                r['stages']>r['attempts'] or r['interval50_ns']>r['interval99_ns']):
                return {'state':'inconsistent'}
            if r['timing_n']>=120:
                last_timed={k:r[k] for k in ('timing_n','interval50_ns','interval99_ns','callback99_ns','native99_ns')}
        except (KeyError,ValueError):
            return {'state':'incomplete'}
        previous=r
        count+=1
    if not count:
        return {'state':'boot_only'}
    return {'state':'observed','records':count,
            'counters':{k:previous[k] for k in monotone},
            'host_cadence':{k:previous[k] for k in cadence} if cadence[0] in previous else None,
            'host_timing':last_timed or None,
            'scope':'metadata_only','game_pixels_verified':False,'generated_display_verified':False}


if __name__=='__main__':
    print(json.dumps(assess(Path(sys.argv[1]).read_text(encoding='utf-8-sig')),indent=2))
