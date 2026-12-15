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
from collect import F7LOG, HOSTLOG, HOST, fresh, host_rows, matching_pid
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
        if any(not re.fullmatch('[0-9]{1,20}',row.get(k,'')) or int(row[k])==0
               for k in ('epoch','serial')):
            continue
        out[key]={k:row.get(k) for k in ('stage','epoch','serial','hr','returned')}
        out[key]['hr']=hr.lower() if returned=='1' else None
    stats=list(fields(data,'LDGF_F7_INTERNAL_STATS'))
    counter=stats[-1] if stats else sends[-1] if sends else None
    if counter and all(re.fullmatch('[0-9]{1,20}',counter.get(k,'')) for k in ('attempted','sent','failed')):
        out['counts']={k:int(counter[k]) for k in ('attempted','sent','failed')}
    first=out['first']
    if first:
        out['state']='sent_host_unknown' if first['stage']=='type8_submit' and first['hr']=='00000000' else first['stage']+'_failed'
    elif out['counts'] and out['counts']['attempted']==0 and not sends:
        out['state']='not_called'
    return out


def summarize(nonce, logs, expected, identities, disk, end, source):
    endpoints={}
    for role,data in logs.items():
        rows=list(fields(data,'LDGF_C18_START'))
        row=rows[0] if len(rows)==1 else {}
        created=row.get('created_ft','')
        pid=row.get('pid','')
        match=(bool(re.fullmatch('[0-9a-f]{32}',nonce)) and row.get('launch')==nonce
               and row.get('role')==role and created.isdigit() and int(created)>0
               and pid.isdigit() and int(pid)>0 and identities.get(role)==(int(pid),int(created)))
        digest=row.get('module_sha256')
        def effective(tag):
            values=[x.get('enabled') for x in fields(data,tag)]
            return values[0]=='1' if match and len(values)==1 and values[0] in ('0','1') else None
        endpoints[role]=dict(launch=row.get('launch'),pid=int(pid) if pid.isdigit() else None,
            created_ft=created or None,instance_verified=match,module_sha256=digest,
            build_match=bool(match and digest and expected.get(MODULE[role])==digest),
            effective={tag:effective(tag) for tag in CONFIG[role]})
    linked=all(e['instance_verified'] for e in endpoints.values())
    result=dict(version='c18-v1',source=source,launch=nonce,end=end,disk=disk,
        endpoints=endpoints,linked=linked,requested={'continuous':1,'prehud':1},
        first=None,first_failure=None,counts=None,host_received=None,window=None,
        pixels='unexamined',state='unassociated')
    # The producer can be independently authenticated even when the Host
    # extension never starts. Preserve local evidence without pairing logs.
    if not linked:
        if endpoints.get('f7',{}).get('instance_verified'):
            result['producer_only']=producer_observation(nonce,logs['f7'])
        return result
    data=logs['f7']
    stats=list(fields(data,'LDGF_F7_INTERNAL_STATS'))
    sends=[r for r in fields(data,'LDGF_C18_SEND') if r.get('launch')==nonce]
    for key,kind in [('first','first'),('first_failure','first_failure')]:
        rows=[r for r in sends if r.get('kind')==kind]
        if len(rows)==1:
            result[key]={k:rows[0].get(k) for k in ('stage','epoch','serial','hr','returned')}
            if rows[0].get('returned')!='1':result[key]['hr']=None
    counter=stats[-1] if stats else sends[-1] if sends else None
    if counter:result['counts']={k:int(counter[k]) for k in ('attempted','sent','failed')}
    result['window']=bool(list(fields(logs['host'],'LDGF_C16_WINDOW_ARM')))
    first=result['first']
    if not first:
        result['state']='not_called' if counter and counter.get('attempted')=='0' else 'no_first_receipt'
    elif first['stage']=='type8_submit' and first['hr']=='00000000':
        result['host_received']=any(r.get('launch')==nonce and
          (r.get('epoch'),r.get('serial'))==(first['epoch'],first['serial'])
          for r in fields(logs['host'],'LDGF_C18_RX'))
        result['state']='sent_received' if result['host_received'] else 'sent_no_host_receipt'
    else:result['state']=first['stage']+'_failed'
    return result


def probe_host(root, start):
    """A failed process probe is unknown, not an instruction to discard F7."""
    try:
        pid=matching_pid(host_rows(),(root/HOST).resolve(),start//1_000_000)
        if not pid:
            return None,'no_unique_host'
        # Revalidate the current instance and image path at the second lookup.
        ps=f"$p=Get-Process -Id {pid} -ErrorAction Stop; if($p.Path -eq (Resolve-Path '{HOST}').Path){{$p.StartTime.ToUniversalTime().ToFileTimeUtc()}}"
        r=subprocess.run(['powershell.exe','-NoProfile','-Command',ps],
                         capture_output=True,text=True,timeout=8)
        if r.returncode==0 and r.stdout.strip().isdigit() and int(r.stdout.strip())>0:
            return (pid,int(r.stdout.strip())),'observed'
        return None,'instance_unavailable'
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


def run(a):
    root=Path.cwd()
    nonce=os.environ['LDGF_C18_LAUNCH']
    meta=json.loads((root/'bin/LDGF-C18/build.json').read_text(encoding='utf-8-sig'))
    disk=check_expected(root,meta['expected'])
    start=(int(a.start_ft)-116444736000000000)*100
    game_identity=(a.game_pid,int(a.game_ft))
    end='timeout'
    deadline=time.monotonic()+120
    while True:
        result=observe_once(root,nonce,meta['expected'],game_identity,disk,start,end)
        if result['linked'] and result['first'] and result['counts'] and result['window']:
            end='observed';break
        if time.monotonic()>=deadline:
            break
        time.sleep(1)
    result['end']=end
    result['build']=meta['build']
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for name in ('game-pid','game-ft','start-ft'):p.add_argument('--'+name,type=int,required=True)
    args=p.parse_args()
    try: result=run(args)
    except Exception as exc:
        result=dict(version='c18-v1',launch=os.getenv('LDGF_C18_LAUNCH'),source='runtime',
                    state='collector_error',error_type=type(exc).__name__,linked=False,pixels='unexamined')
    target=Path('bin')/('C18-'+os.environ['LDGF_C18_LAUNCH']+'.json')
    with target.open('x',encoding='utf-8') as f:json.dump(result,f,indent=2)
