#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Local review of the three C50 logs. No raw IDs, names, paths or pixels in the output."""
import argparse
from collections import defaultdict,Counter
import json,re
from c49_review import lines,review as review49,review48

def check(host):
    frames=defaultdict(dict)
    cfg=[];old=[];marks=defaultdict(list)
    timing={};costs=Counter();sources=defaultdict(list)
    c=Counter();unknown=Counter()
    for n,line in enumerate(host):
        m=re.search(r'\bLDGF_(C50_(?:CONFIG|PAIR|MARK|RIGID|DRAW|TIMING|SOURCE|COST)|C49_(?:CONFIG|QUEUE|DONE)|C48_WINDOW)\s',line)
        if not m:continue
        fields=re.findall(r'(\w+)=([^\s]+)',line[m.end():])
        if len(dict(fields))!=len(fields):raise ValueError('duplicate field')
        r={k:int(v) for k,v in fields if re.fullmatch(r'\d{1,20}',v)}
        k=m[1].split('_')[-1]
        if k=='CONFIG':
            if m[1]=='C50_CONFIG':cfg.append(r)
            else:old.append(line)
            continue
        if k=='TIMING':
            timing={tag:r.get(tag) for tag in ('linked','unlinked','serial')}
            continue
        key=tuple(r.get(i,0) for i in ('generation','epoch','serial'))
        if k=='COST':
            spans=('stage','capture','before','present','after')
            if (r.get('n')==256 and min(key)>0 and all(prefix+j in r for prefix in ('peak_','sum_') for j in spans) and
                sum(r['peak_'+j] for j in spans)==r.get('peak_us') and
                0<=r.get('over16',-1)<=r.get('over10',-1)<=256 and 0<=r.get('capture_over1',-1)<=256):
                costs.update({j:r[j] for j in ('n','over10','over16','capture_over1')})
                costs.update({'sum_'+j:r['sum_'+j] for j in spans})
            else:unknown['bad_timing']+=1
            continue
        if k=='SOURCE':
            sources[key].append((n,r))
            continue
        if k=='MARK':
            marks[key].append((n,r))
            continue
        g=frames[key+(r.get('uid',0),)]
        if k in g:g['invalid']=True
        g[k]=(n,r,line)
    good=len(cfg)==len(old)==1 and all(cfg[0].get(k)==v for k,v in (('enabled',1),('sdk',0),('submit',0),('budget',8)))
    attempts=Counter(g['QUEUE'][1].get('attempt') for g in frames.values() if 'QUEUE' in g)
    for key,g in frames.items():
        if not any(k in g for k in ('PAIR','QUEUE','DONE','DRAW','RIGID')):continue
        if not good or 'invalid' in g or not min(key):
            unknown['ambiguous']+=1;continue
        if any(k not in g for k in ('WINDOW','QUEUE','PAIR','DONE')):
            unknown['missing_receipt']+=1;continue
        seq=[g[k][0] for k in ('QUEUE','WINDOW','PAIR','DONE')]
        basic=review49(old+[g[k][2] for k in ('QUEUE','WINDOW','DONE')])
        a=g['QUEUE'][1];p=g['PAIR'][1];done=g['DONE'][1]
        if seq!=sorted(seq) or attempts[a.get('attempt')]!=1 or basic['private_grid'].get('completed')!=1:
            unknown['unconfirmed_window_or_read']+=1;continue
        if (p.get('acquire')!=a.get('acquire') or p.get('finite')!=576 or
            any(p.get(k)!=1 for k in ('wait','final_fence','original_ok','same_after')) or
            any(p.get(k)!=0 for k in ('sdk','submit','color_diff','depth_diff','motion_diff')) or
            p.get('early_moving')!=p.get('late_moving') or p.get('late_moving')!=done.get('moving')):
            unknown['inconsistent_pair']+=1;continue
        if (not all(0<=p.get(k,-1)<256 for k in ('producer','reader')) or
            p.get('route') not in (0,1,2) or (p['route']==2)!=(p['producer']!=p['reader'])):
            unknown['unconfirmed_route']+=1;continue
        c['private_pair']+=1
        c['separate_family' if p['route']==2 else 'same_queue']+=1
        c['pixels']+=576;c['moving']+=p['late_moving']
        def joined(k):
            idx,row,_=g.get(k,(-1,{},None))
            return row if seq[1]<idx<seq[2] and row.get('acquire')==a['acquire'] else {}
        d=joined('DRAW')
        proof=marks[key[:3]]
        if (len(proof)==1 and proof[0][0]<seq[0] and proof[0][1].get('copied')==1 and
            proof[0][1].get('replay')==0 and proof[0][1].get('post')==d.get('post') and
            0<d.get('stage',0)<d.get('candidate',0)<d.get('post',0)<key[3] and
            d.get('sampled')==576 and d.get('independent_ui')==d.get('submit')==0 and
            all(0<=d.get(k,-1)<=576 for k in ('first','tail','both','undone','alpha')) and
            d['undone']<=d['both']<=min(d['first'],d['tail']) and
            d['first']+d['tail']-d['both']<=576 and
            d['first']+d['tail']-d['both']-d['undone']==done['changed']):
            c['draw_brackets']+=1
            sample=sources[key[:3]]
            if len(sample)==1 and sample[0][0]<proof[0][0]:
                a0=sample[0][1]
                if (a0.get('stage')==d['stage'] and a0.get('candidate')==d['candidate'] and
                    a0.get('independent_ui')==a0.get('fetch_proven')==0 and a0.get('sampler0') in (1,2)):
                    c['distinct_image_at_slot0' if a0['sampler0']==2 else 'same_image_at_slot0']+=1
                else:unknown['sampler0_unknown']+=1
            else:unknown['source_missing']+=1
            for k in ('first','tail','both','undone','alpha'):c[k]+=d[k]
        else:unknown['draw_unobserved_or_conflict']+=1
        z=joined('RIGID')
        if (z.get('camera')==p.get('camera')==1 and z.get('model')==0 and
            all(0<=z.get(k,-1)<=576 for k in ('expected','scene','projected','matched','zero','unexpected')) and
            z['matched']+z['zero']<=z['expected']<=z['projected']<=z['scene'] and
            z['matched']+z['zero']+z['unexpected']<=z['projected']):
            for k in ('expected','matched','zero','unexpected'):c[k]+=z[k]
        else:unknown['camera_unconfirmed']+=1
    if costs['n']:
        timing['intervals']=costs['n']
        timing['mean_us']={tag[4:]:round(v/costs['n'],2) for tag,v in costs.items() if tag.startswith('sum_')}
        timing.update({tag:costs[tag] for tag in ('over10','over16','capture_over1')})
    return dict(enabled=good,observed=dict(c),unverified=dict(unknown),timing=timing,
                scope='private original-Present diagnostics only, independent UI, model motion, SDK reads and generated display unverified')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for k in ('host','f7','studio'):ap.add_argument(k)
    args=ap.parse_args()
    report=check(lines(args.host))
    baseline=review48(lines(args.host),lines(args.f7),lines(args.studio))
    report['client_linked']=baseline['packet_overlap_and_client_stamp']
    report['controls']=baseline
    performance=review49(lines(args.host))
    for k in ('queue_cpu_us','flow','worst_spikes'):report[k]=performance[k]
    print(json.dumps(report,indent=2))
