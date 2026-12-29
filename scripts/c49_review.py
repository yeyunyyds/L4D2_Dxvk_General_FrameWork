#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Review C49 private before-Present work and C48 controls. No raw-log export."""
import argparse
from collections import Counter, defaultdict
import json
import re
from c48_review import lines, review as review48

def review(host):
    frames = defaultdict(dict)
    configs, spikes, flow, costs = [], [], {}, []
    errors = Counter()
    for index, line in enumerate(host):
        tag = re.search(r'\bLDGF_(C48_WINDOW|C49_(?:CONFIG|QUEUE|DONE|FLOW|SPIKE))\s', line)
        if not tag:
            continue
        pairs = re.findall(r'(\w+)=([^\s]+)', line[tag.end():])
        if len(dict(pairs)) != len(pairs):
            raise ValueError("duplicate field")
        r = {k:int(v) for k,v in pairs if re.fullmatch(r'\d{1,20}',v)}
        kind = tag[1][4:]
        if kind == 'CONFIG':
            configs.append(r)
        elif kind == 'FLOW':
            keys = 'attempts full retired rescued dropped other prev_queued prev_fenced drop_queued drop_fenced spikes'.split()
            if all(k in r for k in keys) and r['rescued']<=r['full']<=r['attempts'] and r['drop_queued']+r['drop_fenced']<=r['dropped']:
                flow={k:r[k] for k in keys}
            else:
                errors['bad_flow']+=1
        elif kind == 'SPIKE':
            parts = 'to_stage_us capture_us to_before_us present_us after_us'.split()
            if (r.get('linked')==1 and all(k in r for k in parts) and
                sum(r[k] for k in parts)==r.get('total_us') and r['total_us']>=50000):
                spikes.append({k:r[k] for k in ['total_us']+parts})
            else:
                errors['unlinked_spike']+=1
        else:
            key=tuple(r.get(k,0) for k in ('generation','epoch','serial','uid'))
            g=frames[key]
            if min(key)<1 or kind in g:
                g['bad']=True
            g[kind]=(index,r)
    good = len(configs)==1 and all(configs[0].get(k)==v for k,v in [('enabled',1),('budget',8),('submit',0)])
    counts = Counter()
    for key,g in frames.items():
        if 'QUEUE' not in g and 'DONE' not in g:
            continue
        if not good or 'bad' in g:
            errors['session_or_duplicate']+=1
            continue
        if 'QUEUE' not in g or 'WINDOW' not in g:
            errors['missing_pair']+=1
            continue
        iq,q=g['QUEUE']
        iw,w=g['WINDOW']
        if (iq>=iw or q.get('acquire',0)<=0 or q['acquire']!=w.get('acquire') or
            any(w.get(k)!=1 for k in ('open','exact','bound','event_scope')) or
            w.get('event') not in (1,2) or w.get('gate')!=8 or w.get('submit')!=0 or
            q.get('borrowed')!=0 or q.get('submit')!=0 or not 1<=q.get('attempt',0)<=8):
            errors['wrong_window']+=1
            continue
        if q.get('queued')!=1 or q.get('same_after')!=1:
            errors['not_queued_or_expired']+=1
            continue
        counts['exact_queued']+=1
        if 'cpu_us' in q:
            costs.append(q['cpu_us'])
        if 'DONE' not in g:
            errors['unobserved_completion']+=1
            continue
        ix,x=g['DONE']
        if (ix<=iw or x.get('acquire')!=q['acquire'] or x.get('polls',0)<1 or
            any(x.get(k)!=1 for k in ('original_ok','same_after','copy_return','read_fence','reference')) or
            x.get('sampled')!=576 or x.get('finite')!=576 or
            any(x.get(k)!=0 for k in ('mismatch','invalid','hud_certified','submit')) or
            any(not 0<=x.get(k,-1)<=576 for k in ('changed','alpha','moving'))):
            errors['wrong_completion_or_pixels']+=1
            continue
        counts['completed']+=1
        counts['completed_from_pending']+=w['event']==1
        for k in ('sampled','changed','alpha','moving'):
            counts[k]+=x[k]
    return dict(enabled=good,private_grid=dict(counts),exceptions=dict(errors),queue_cpu_us=costs,
                flow=flow,worst_spikes=sorted(spikes,key=lambda x:-x['total_us'])[:5],
                scope="same producer queue only, no UI, SDK or generated display certification")

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for k in ('host','f7','studio'):
        parser.add_argument(k)
    args=parser.parse_args()
    result=review(lines(args.host))
    base=review48(lines(args.host),lines(args.f7),lines(args.studio))
    result['controls']=base
    result['client_linked']=base['packet_overlap_and_client_stamp']
    print(json.dumps(result,indent=2))
