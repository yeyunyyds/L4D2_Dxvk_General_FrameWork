"""Bounded companion for Start-C16.cmd. No pixels or raw logs in the summary."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.extend([str(ROOT/'c16'), str(ROOT/'c16_raw')])
from collect import F7LOG, HOSTLOG, HOST, fresh, host_rows
from verify_install import check_expected

MODULE = {'f7':'bin/neko/plugins/LDGFF7Stage.dll',
          'host':'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll'}
CONFIG = {'f7':('LDGF_F7_CONTINUOUS_PRODUCER','LDGF_F7_PREHUD_CONFIG'),
          'host':('LDGF_F7_CONTINUOUS_CONFIG','LDGF_F7_ASYNC_GPU_CONFIG',
                  'LDGF_C03_PREHUD_CONFIG','LDGF_C03_DISPLAY_RESIDUAL_CONFIG')}


def fields(data, tag):
    for raw in data.splitlines():
        cols=raw.decode('ascii','replace').split()
        if cols and cols[0]==tag:
            yield dict(k.split('=',1) for k in cols[1:] if '=' in k)


def uint(value, bits=64):
    # Log fields are ASCII unsigned integers, not arbitrary Python ints.
    if not isinstance(value,str) or not re.fullmatch('[0-9]{1,20}',value):
        return None
    n=int(value)
    return n if n < (1 << bits) else None


def query_owner(nonce, data, first):
    """Match a single immediate-entry observation to a complete first receipt."""
    if not comparable_receipt(first):
        return None
    matches=[r for r in fields(data,'LDGF_C18_QUERY_OWNER')
             if r.get('launch')==nonce and r.get('epoch')==first['epoch']
             and r.get('serial')==first['serial']]
    if len(matches)!=1:
        return None
    row=matches[0]
    status,name,digest=(row.get(key,'') for key in
                        ('owner_status','module_base_name','backing_file_sha256'))
    if row.get('slot')!='IUnknown_QueryInterface' or row.get('downstream_unknown')!='1':
        return None
    if status=='image':
        if not re.fullmatch(r'[a-zA-Z0-9_.-]{1,127}',name):
            return None
        if digest!='unknown' and not re.fullmatch('[0-9a-f]{64}',digest):
            return None
    elif (status not in ('mapping_unavailable','non_image','module_unavailable')
          or name!='unknown' or digest!='unknown'):
        return None
    return dict(status=status,module=None if name=='unknown' else name,
                backing_file_sha256=None if digest=='unknown' else digest,
                epoch=first['epoch'],serial=first['serial'],downstream_unknown=True)


def producer_observation(nonce, data):
    """Local F7 evidence only; never infer Host arrival or activation cause."""
    out=dict(first=None,first_failure=None,counts=None,state='no_first_receipt')
    sends=[r for r in fields(data,'LDGF_C18_SEND') if r.get('launch')==nonce]
    for key in ('first','first_failure'):
        rows=[r for r in sends if r.get('kind')==key]
        if len(rows)!=1:
            continue
        row=rows[0]
        stage,returned,hr=row.get('stage'),row.get('returned'),row.get('hr')
        if stage not in ('query_interface','query_no_stream','activate','type8_submit','exception'):
            continue
        if returned not in ('0','1') or (returned=='1' and not re.fullmatch('[0-9a-fA-F]{8}',hr or '')):
            continue
        if not uint(row.get('epoch'),32) or not uint(row.get('serial')):
            continue
        out[key]={k:row.get(k) for k in ('stage','epoch','serial','hr','returned')}
        out[key]['hr']=hr.lower() if returned=='1' else None
    stats=list(fields(data,'LDGF_F7_INTERNAL_STATS'))
    counter=stats[-1] if stats else sends[-1] if sends else None
    if counter:
        counts={k:uint(counter.get(k)) for k in ('attempted','sent','failed')}
        if all(v is not None for v in counts.values()):
            out['counts']=counts
    first=out['first']
    owner=query_owner(nonce,data,first)
    if owner is not None:out['query_owner']=owner
    if first:
        out['state']='sent_host_unknown' if first['stage']=='type8_submit' and first['hr']=='00000000' else first['stage']+'_failed'
    elif out['counts'] and out['counts']['attempted']==0 and not sends:
        out['state']='not_called'
    return out


def summarize(nonce, logs, expected, identities, disk, end, source):
    endpoints={}
    for role in MODULE:
        data=logs.get(role,b'')
        rows=list(fields(data,'LDGF_C18_START'))
        row=rows[0] if len(rows)==1 else {}
        created=row.get('created_ft','')
        pid=uint(row.get('pid'),32)
        created_value=uint(created)
        match=(bool(re.fullmatch('[0-9a-f]{32}',nonce)) and row.get('launch')==nonce
               and row.get('role')==role and bool(created_value) and bool(pid)
               and identities.get(role)==(pid,created_value))
        digest=row.get('module_sha256')
        def effective(tag):
            values=[x.get('enabled') for x in fields(data,tag)]
            return values[0]=='1' if match and len(values)==1 and values[0] in ('0','1') else None
        endpoints[role]=dict(launch=row.get('launch'),pid=pid,
            created_ft=created or None,instance_verified=match,module_sha256=digest,
            build_match=bool(match and digest and expected.get(MODULE[role])==digest),
            effective={tag:effective(tag) for tag in CONFIG[role]})
    # The disk manifest alone cannot identify the binaries already loaded.
    scoped={role:[row.get('launch_scope','shared_env') for row in fields(logs.get(role,b''),'LDGF_C18_START')]
            for role in MODULE}
    linked=all(e['build_match'] for e in endpoints.values()) and all(
        tags==['shared_env'] for tags in scoped.values())
    wrong_build=any(e['instance_verified'] and not e['build_match']
                    for e in endpoints.values())
    result=dict(version='c18-v1',source=source,launch=nonce,end=end,disk=disk,
        endpoints=endpoints,linked=linked,requested={'continuous':1,'prehud':1},
        first=None,first_failure=None,counts=None,host_received=None,window=None,
        pixels='unexamined',state='loaded_build_unverified' if wrong_build else 'unassociated')
    # The producer can be independently authenticated even when the Host
    # extension never starts. Preserve local evidence without pairing logs.
    if not linked:
        if endpoints['f7']['build_match']:
            result['producer_only']=producer_observation(nonce,logs['f7'])
        return result
    local=producer_observation(nonce,logs['f7'])
    for key in ('first','first_failure','counts'):
        result[key]=local[key]
    if 'query_owner' in local:result['query_owner']=local['query_owner']
    result['window']=bool(list(fields(logs['host'],'LDGF_C16_WINDOW_ARM')))
    result['state']=local['state']
    first=result['first']
    if local['state']=='sent_host_unknown':
        result['host_received']=any(r.get('launch')==nonce and
          (r.get('epoch'),r.get('serial'))==(first['epoch'],first['serial'])
          for r in fields(logs['host'],'LDGF_C18_RX'))
        result['state']='sent_received' if result['host_received'] else 'sent_no_host_receipt'
    return result


def host_candidate(rows, expected, started_ns):
    """Return a unique current Host candidate, without exposing other paths."""
    if not isinstance(rows,list) or not all(isinstance(row,dict) for row in rows):
        return None,'probe_error'
    if not rows:
        return None,'host_process_absent'
    base=os.path.normcase(str(expected))
    same=[row for row in rows if isinstance(row.get('exe'),str) and
          os.path.normcase(os.path.abspath(row['exe']))==base]
    if not same:
        return None,('host_path_unavailable' if any(not row.get('exe') for row in rows)
                     else 'host_path_mismatch')
    good=[(row['pid'],row['started']) for row in same if type(row.get('pid')) is int
          and 0<row['pid']<2**32 and type(row.get('started')) is int]
    if len(good)!=len(same):
        return None,'host_start_unavailable'
    active=[(pid,ms) for pid,ms in good if ms>=started_ns//1_000_000]
    if not active:
        return None,'host_predates_launch'
    if len(active)!=1:
        return None,'host_ambiguous'
    return active[0],'candidate'


def probe_host(root, start):
    """A failed process probe is unknown, not an instruction to discard F7."""
    try:
        candidate,state=host_candidate(host_rows(),(root/HOST).resolve(),start)
        if not candidate:
            return None,state
        pid,listed_ms=candidate
        # Revalidate the current instance and image path at the second lookup.
        ps=f"$p=Get-Process -Id {pid} -ErrorAction Stop; if($p.Path -eq (Resolve-Path '{HOST}').Path){{$p.StartTime.ToUniversalTime().ToFileTimeUtc()}}"
        r=subprocess.run(['powershell.exe','-NoProfile','-Command',ps],
                         capture_output=True,text=True,timeout=8)
        ft=uint(r.stdout.strip()) if r.returncode==0 else None
        if not ft:
            return None,'instance_unavailable'
        ns=(ft-116444736000000000)*100
        # CIM is millisecond-resolution. Do not accept a reused PID just
        # because it refers to another executable instance at the same path.
        if ns<start or abs(ns//1_000_000-listed_ms)>1:
            return None,'host_instance_changed'
        return (pid,ft),'observed'
    except (OSError,ValueError,subprocess.SubprocessError):
        return None,'probe_error'


def observe_once(root, nonce, expected, game_identity, disk, start, end):
    # Never carry the previous poll's Host identity into a fresh observation.
    identities={'f7':game_identity}
    host_identity,probe=probe_host(root,start)
    if host_identity:
        identities['host']=host_identity
    logs={}
    reads={}
    for role,path in [('f7',F7LOG),('host',HOSTLOG)]:
        try:
            logs[role]=fresh(root/path,start)
            reads[role]='observed' if logs[role] else 'not_observed'
        except OSError:
            logs[role]=b''
            reads[role]='read_error'
    result=summarize(nonce,logs,expected,identities,disk,end,'runtime')
    result['host_probe']=probe
    result['log_reads']=reads
    return result



def comparable_receipt(value):
    # A truncated receipt is missing evidence, not a contradictory outcome.
    if not isinstance(value, dict) or not all(k in value for k in
            ('stage','returned','hr','epoch','serial')):
        return None
    stage, returned, hr = value['stage'], value['returned'], value['hr']
    if stage not in ('query_interface','query_no_stream','activate','type8_submit','exception'):
        return None
    if returned == '1':
        if not isinstance(hr,str) or not re.fullmatch('[0-9a-fA-F]{8}',hr):
            return None
        hr=hr.lower()
    elif returned != '0' or hr is not None:
        return None
    epoch, serial = uint(value['epoch'],32), uint(value['serial'])
    if not epoch or not serial:
        return None
    return dict(stage=stage,returned=returned,hr=hr,epoch=epoch,serial=serial)


def retain_verified(retained, observation, poll):
    """Bounded historical receipts. Do not change the latest poll's association."""
    endpoints=observation.get('endpoints',{})
    f7=endpoints.get('f7',{})
    host=endpoints.get('host',{})
    if not f7.get('instance_verified'):
        return
    paired=(observation.get('linked') is True and host.get('instance_verified') is True)
    scope='paired' if paired else 'producer_only'
    data=observation if paired else observation.get('producer_only',{})
    first=data.get('first')
    first_failure=data.get('first_failure')
    counts=data.get('counts')
    received=data.get('host_received') if paired else None
    window=data.get('window') if paired else None
    # A mere START line, an absent first result, or a failed Host lookup
    # is not an observed Type8 outcome. Retain only actual telemetry.
    if first is None and first_failure is None and counts is None and window is not True:
        return
    snapshot=dict(poll=poll,scope=scope,launch=observation.get('launch'),state=data.get('state'),
                  first=first,first_failure=first_failure,counts=counts,
                  host_received=received,window=window,
                  f7_instance={'pid':f7['pid'],'created_ft':f7['created_ft'],
                               'build_match':f7['build_match'],'module_sha256':f7.get('module_sha256')})
    if 'query_owner' in data:snapshot['query_owner']=data['query_owner']
    if paired:
        snapshot['host_instance']={'pid':host['pid'],'created_ft':host['created_ft'],
                                   'build_match':host['build_match']}
    previous=retained.get(scope)
    instance=snapshot['f7_instance']
    if (instance['build_match'] is True and instance['pid'] and instance['created_ft']
            and re.fullmatch('[0-9a-f]{64}',instance['module_sha256'] or '')
            and snapshot['launch'] and snapshot['launch']==f7.get('launch')):
        for name in ('producer_only','paired'):
            old=retained.get(name)
            if not old or old.get('launch')!=snapshot['launch'] or old['f7_instance']!=instance:
                continue
            for field in ('first','first_failure'):
                before=old.get(field)
                after=snapshot[field]
                lhs, rhs = comparable_receipt(before), comparable_receipt(after)
                if lhs is None or rhs is None:
                    continue
                differing=[key for key in lhs if lhs[key]!=rhs[key]]
                if differing:
                    retained['conflicting_'+field]=True
                    # Keep one witness per kind even if the strongest scope changes later.
                    retained.setdefault('conflicts',{}).setdefault(field,dict(
                        launch=snapshot['launch'],f7_instance=instance,fields=differing,
                        earlier=dict(poll=old['poll'],scope=name,receipt=before),
                        later=dict(poll=poll,scope=scope,receipt=after)))
    # Prefer a first result and a real receiver receipt over mere counters or
    # window presence. On equal evidence strength, preserve the newest poll.
    def strength(item):
        return (int(item['first'] is not None),int(item['host_received'] is True),
                int(item['first_failure'] is not None),int(item['counts'] is not None),
                int(item['window'] is True),int('query_owner' in item))
    if previous is None or strength(snapshot)>=strength(previous):
        retained[scope]=snapshot



def run(a):
    root=Path.cwd()
    nonce=os.environ['LDGF_C18_LAUNCH']
    launcher_status=getattr(a,'launcher_status','started')
    if launcher_status!='started' or a.game_pid<=0 or a.game_ft<a.start_ft:
        # Never fall back to a similarly named live process or stale log.
        reason=launcher_status if launcher_status!='started' else 'identity_unavailable'
        return dict(version='c18-v1',launch=nonce,source='runtime',
                    state='game_start_unverified',launcher_status=reason,linked=False,
                    first=None,first_failure=None,host_received=None,window=None,
                    pixels='unexamined',observations=0)
    meta=json.loads((root/'bin/LDGF-C18/build.json').read_text(encoding='utf-8-sig'))
    disk=check_expected(root,meta['expected'])
    start=(int(a.start_ft)-116444736000000000)*100
    game_identity=(a.game_pid,int(a.game_ft))
    end='timeout'
    deadline=time.monotonic()+120
    retained={}
    polls=0
    while True:
        result=observe_once(root,nonce,meta['expected'],game_identity,disk,start,end)
        polls+=1
        retain_verified(retained,result,polls)
        first=result['first']
        if result['linked'] and first and result['counts'] and result['window']:
            # A successful Type8 return is not proof its matching Host receipt
            # has reached the readable log. Keep polling within the same bound.
            submitted=first['stage']=='type8_submit' and first['hr']=='00000000'
            if not submitted or result['host_received'] is True:
                end='observed';break
        if time.monotonic()>=deadline:
            break
        time.sleep(1)
    # The top-level state remains ONLY the final live observation; these
    # separately labeled entries are snapshots from earlier verified polls.
    result['retained_evidence']=retained
    result['observations']=polls
    result['end']=end
    result['build']=meta['build']
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for name in ('game-pid','game-ft','start-ft'):p.add_argument('--'+name,type=int,required=True)
    p.add_argument('--launcher-status',choices=('started','start_failed','identity_unavailable'),default='started')
    args=p.parse_args()
    try: result=run(args)
    except Exception as exc:
        result=dict(version='c18-v1',launch=os.getenv('LDGF_C18_LAUNCH'),source='runtime',
                    state='collector_error',error_type=type(exc).__name__,linked=False,pixels='unexamined')
    target=Path('bin')/('C18-'+os.environ['LDGF_C18_LAUNCH']+'.json')
    with target.open('x',encoding='utf-8') as f:json.dump(result,f,indent=2)
