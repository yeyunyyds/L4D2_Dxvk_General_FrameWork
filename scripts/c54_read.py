#!/usr/bin/env python3
"""Summarize a single C54 Host log without sharing paths, raw records or client data."""
import json
import sys
from pathlib import Path


SCHEMA={
    145: 'gen render epoch serial state checks generated',
    155: 'gen render epoch serial state checks allocations closes submitted completed busy rejected failed resets discontinuous camera_pairs camera_fallbacks record_ns completion_ns max_record_ns max_completion_ns generated',
    143: 'gen render epoch serial callbacks distinct color_format depth_format cancelled pixels',
    118: 'attempts paired rejected unavailable busy last_render last_serial operation hud_certified',
    120: 'attempts paired rejected unavailable busy last_render last_view operation mesh_certified',
    122: 'joined gen render epoch serial indexed screen content_verified',
    126: 'actor_only screen_only both ambiguous wrong_order gap no_projection candidates unconfirmed content_verified',
    130: 'actor_disturbed screen_disturbed last_stride actor_textures screen_textures actor_shaders screen_shaders contents',
    136: 'present_owner last_present native_ok invalid generated',
    137: 'serial gpu matching_bindings pixels',
}


def _groups(lines):
    """Keep related lines within the writer's single Report snapshot."""
    groups=[]
    for line in lines:
        head,*fields=line.split(' ')
        if head=='LDGF_C54':
            groups.append((line,{}))
            continue
        if not groups or head not in {f'LDGF_C{k}' for k in SCHEMA}:
            raise ValueError('unexpected_record')
        tag=int(head[6:])
        block=groups[-1][1]
        if tag in block:
            raise ValueError('malformed')
        pairs=[x.partition('=') for x in fields]
        if any(not sep or not v.isascii() or not v.isdecimal() for k,sep,v in pairs):
            raise ValueError('malformed')
        if len({k for k,sep,v in pairs})!=len(pairs):
            raise ValueError('malformed')
        if [k for k,sep,v in pairs]!=SCHEMA[tag].split():
            raise ValueError('incomplete')
        row={k:int(v) for k,sep,v in pairs}
        if any(row.get(k,0) for k in ('generated','hud_certified','mesh_certified','contents','pixels','content_verified')):
            raise ValueError('profile_mismatch')
        block[tag]=row
    return groups


def _field(groups):
    owner=any(136 in x or 137 in x for _,x in groups)
    order=[136,118,120,130,122,137,126] if owner else [118,120,130,122,126]
    preflight=any(143 in g for _,g in groups)
    if preflight:
        if not owner:
            raise ValueError('inconsistent')
        order.insert(-1,143)
    capture=any(145 in g for _,g in groups)
    if capture:
        if not preflight:
            raise ValueError('inconsistent')
        order.insert(-1,145)
    field_gpu=any(155 in g for _,g in groups)
    if field_gpu:
        if not preflight:
            raise ValueError('inconsistent')
        order.insert(-1,155)
    evidence={'sample_completed':False,'fixture_pair_verified':False,'gpu_pair_observed':False,'integration':owner,'joined_observed':False,'bindings_observed':False,
              'gpu_field_completed':0,'gpu_field_verified':False,'gpu_field_checks':0,'gpu_field_submitted':0,'gpu_field_camera_pairs':0}
    completed_pairs={}
    for line,g in groups:
        if list(g)!=order:
            raise ValueError('incomplete')
        joint=g[122]
        base=dict(x.split('=',1) for x in line.split()[1:])
        if joint['joined']:
            if str(joint['gen'])!=base.get('gen'):
                raise ValueError('inconsistent')
            if not all(joint[k] for k in ('gen','epoch','serial','render','indexed','screen')) or joint['indexed']>=joint['screen']:
                raise ValueError('inconsistent')
            evidence['joined_observed']=True
        if owner:
            native,bind=g[136],g[137]
            if (str(native['native_ok'])!=base.get('ok') or str(native['invalid'])!=base.get('invalid')
                or bind['serial']!=joint['serial'] or native['present_owner']>1 or bind['gpu']>1
                or bind['matching_bindings']>1 or (bind['matching_bindings'] and not (joint['joined'] and bind['gpu']))):
                raise ValueError('inconsistent')
            evidence['bindings_observed'] |= bool(bind['matching_bindings'])
            evidence['present_owner']=bool(native['present_owner'])
            if preflight:
                gpu=g[143]
                if (any(gpu[k]!=joint[k] for k in ('gen','render','epoch','serial'))
                    or gpu['callbacks']>1 or gpu['distinct']>1 or gpu['cancelled']>1
                    or (gpu['callbacks'] and not bind['matching_bindings'])
                    or ((gpu['cancelled'] or gpu['distinct']) and not gpu['callbacks'])):
                    raise ValueError('inconsistent')
                completed=False
                if capture:
                    copy=g[145]
                    if (any(copy[k]!=joint[k] for k in ('gen','render','epoch','serial'))
                        or copy['state']>3 or copy['checks']>3 or (copy['checks'] and copy['state']!=2)
                        or (copy['state'] and not bind['matching_bindings'])
                        or (copy['state'] in (1,2) and (gpu['cancelled'] or not gpu['distinct']
                            or gpu['color_format']!=44 or gpu['depth_format']!=129))):
                        raise ValueError('inconsistent')
                    completed=copy['state']==2
                    key=tuple(copy[k] for k in ('gen','render','epoch','serial'))
                    if key in completed_pairs and (not completed or completed_pairs[key]!=copy['checks']):
                        raise ValueError('inconsistent')
                    if completed:
                        completed_pairs[key]=copy['checks']
                    evidence['sample_completed'] |= completed
                    evidence['fixture_pair_verified'] |= completed and copy['checks']==3
                if (gpu['cancelled'] or completed) and gpu['distinct'] and gpu['color_format'] and gpu['depth_format']:
                    evidence['gpu_pair_observed']=True
                    evidence['formats']=[gpu['color_format'],gpu['depth_format']]
        if field_gpu:
            g155=g[155]
            if (g155['state']>3 or g155['checks']>3 or
                (g155['checks'] and g155['state']!=2) or
                (g155['state']==2 and not g155['checks']) or
                g155['completed']>g155['submitted'] or
                g155['allocations']>1 or g155['closes']>1 or
                (g155['closes'] and not g155['allocations']) or
                (g155['camera_pairs']+g155['camera_fallbacks']>g155['submitted'])):
                raise ValueError('inconsistent')
            evidence['gpu_field_completed']=max(evidence['gpu_field_completed'],g155['completed'])
            evidence['gpu_field_submitted']=max(evidence['gpu_field_submitted'],g155['submitted'])
            evidence['gpu_field_camera_pairs']=max(evidence['gpu_field_camera_pairs'],g155['camera_pairs'])
            evidence['gpu_field_checks']=max(evidence['gpu_field_checks'],g155['checks'])
            evidence['gpu_field_verified'] |= g155['state']==2 and g155['checks']==3
        evidence['actor_disturbed']=g[130]['actor_disturbed']
        evidence['screen_disturbed']=g[130]['screen_disturbed']
    if capture:
        evidence['distinct_fixture_pairs']=sum(v==3 for v in completed_pairs.values())
    return evidence


def assess(text):
    lines=text.splitlines()
    if not lines or not lines[0].startswith('LDGF_C54_BOOT '):
        return {'state':'boot_missing'}
    if sum(line.startswith('LDGF_C54_BOOT ') for line in lines)!=1:
        return {'state':'multiple_sessions'}
    try:
        groups=_groups(lines[1:])
    except ValueError as exc:
        return {'state':str(exc) if str(exc) in ('unexpected_record','profile_mismatch','incomplete') else 'malformed'}
    previous={}
    cadence='host_edges host_turns host_run host_peak_us host_breaks'.split()
    count=0
    last_timed={}
    monotone='attempts stages messages probes matching camera alpha_windows pose_pairs adjacent resets bad'.split()
    for line,_ in groups:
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
    try:
        field=_field(groups) if any(g for _,g in groups) else None
    except ValueError as exc:
        return {'state':str(exc)}
    return {'field':field,'state':'observed','records':count,
            'counters':{k:previous[k] for k in monotone},
            'host_cadence':{k:previous[k] for k in cadence} if cadence[0] in previous else None,
            'host_timing':last_timed or None,
            'scope':'metadata_only','game_pixels_verified':False,'generated_display_verified':False}


if __name__=='__main__':
    print(json.dumps(assess(Path(sys.argv[1]).read_text(encoding='utf-8-sig')),indent=2))
