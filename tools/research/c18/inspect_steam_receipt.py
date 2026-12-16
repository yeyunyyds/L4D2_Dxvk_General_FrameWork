"""Read-only intake of the Steam observer ZIP; module presence is not ownership."""
import argparse
import json
from pathlib import Path
import re
from zipfile import ZipFile

from summary import MODULE, fields, producer_observation

CLIENT='bin/dxvk_d3d9.dll'

def is_hash(x):
    return isinstance(x,str) and re.fullmatch(r'[0-9a-f]{64}',x) is not None

def classify(status, manifest, log):
    route=status.get('steam_route') if isinstance(status,dict) else None
    result=dict(inventory='not_observed',vulkan=None,legacy_vulkan_text_match=None,
                client='unknown',module_location_scope='unknown',
                current_f7_verified=False,first=None,query_owner=None,
                downstream_unknown=True, query_entry_client_match=None)
    if not isinstance(route,dict) or status.get('format')!='ldgf-manual-v1':
        return result
    if route.get('state')!='game_identity_verified':
        result['inventory']='game_not_observed'
        return result
    flags=route.get('flags')
    if (route.get('flags_state')=='observed' and isinstance(flags,dict)
        and type(flags.get('vulkan')) is bool):
        if route.get('flags_evidence')=='windows_argv_tokens':
            result['vulkan']=flags['vulkan']
        else:
            result['legacy_vulkan_text_match']=flags['vulkan']
    expected=manifest.get('expected') if isinstance(manifest,dict) else None
    if not isinstance(expected,dict) or not is_hash(expected.get(CLIENT)) or not is_hash(expected.get(MODULE['f7'])):
        result['inventory']='invalid_manifest'
        return result
    mods=route.get('modules')
    if route.get('modules_state')=='observed' and isinstance(mods,list) and all(isinstance(m,dict) for m in mods):
        result['inventory']='observed'
        exact=route.get('module_location_evidence')=='exact_parent_v2'
        result['module_location_scope']='exact_parent' if exact else 'legacy_bin_tree'
        if exact:
            result['nested_dxvk_d3d9_listed']=any(
                str(m.get('name')).lower()=='dxvk_d3d9.dll' and m.get('location')=='game_bin_subdir'
                for m in mods)
        pinned=[m for m in mods if str(m.get('name')).lower()=='dxvk_d3d9.dll' and m.get('location')=='game_bin']
        root=[m for m in mods if str(m.get('name')).lower()=='d3d9.dll' and m.get('location')=='game_root']
        result['game_root_d3d9_loaded']=bool(root)
        digest=pinned[0].get('backing_file_sha256') if len(pinned)==1 else None
        if len(pinned)>1: result['client']='multiple_candidates'
        elif is_hash(digest):
            if exact:
                result['client']='matching_file_loaded' if digest==expected[CLIENT] else 'different_file_loaded'
            else:
                result['client']='matching_file_in_bin_tree' if digest==expected[CLIENT] else 'different_file_in_bin_tree'
        elif pinned: result['client']='loaded_digest_unavailable'
        else: result['client']='not_listed'
    # Manual ZIP can include logs from another run. Only use F7 evidence from
    # the observed executable instance and expected package. Host not inferred.
    pid=route.get('game_pid')
    created=route.get('game_created_ft')
    if type(pid) is not int or not 0<pid<2**32 or not isinstance(created,str) or not re.fullmatch(r'[1-9][0-9]{0,19}',created) or int(created)>=2**64:
        return result
    rows=[v for v in fields(log,'LDGF_C18_START') if v.get('role')=='f7' and
          v.get('pid')==str(pid) and v.get('created_ft')==created]
    if len(rows)!=1:return result
    start=rows[0]
    launch=start.get('launch','')
    if not re.fullmatch('[0-9a-f]{32}',launch) or start.get('module_sha256')!=expected[MODULE['f7']]:
        return result
    scope=start.get('launch_scope','shared_env')
    if scope not in ('shared_env','steam_f7_only'):
        return result
    result['launch_scope']=scope
    result['current_f7_verified']=True
    obs=producer_observation(launch,log)
    result['first']=obs['first']
    owner=obs.get('query_owner')
    result['query_owner']=owner
    # This verifies a backing-file fingerprint for the immediate entry only.
    # An outer wrapper may forward to the expected provider afterward.
    if owner and owner['status']=='image':
        digest=owner['backing_file_sha256']
        if is_hash(digest):
            result['query_entry_client_match']=digest==expected[CLIENT]
    return result

def read_packet(path,manifest_path):
    with manifest_path.open('rb') as f:
        raw=f.read(256*1024+1)
        if len(raw)>256*1024:raise ValueError('oversized build manifest')
        manifest=json.loads(raw)
    with ZipFile(path) as z:
        if len(z.infolist())>32:raise ValueError('unexpected archive layout')
        def get(name,limit,required):
            infos=[i for i in z.infolist() if i.filename==name]
            if not infos and not required:return b''
            if len(infos)!=1 or infos[0].file_size>limit or infos[0].flag_bits&1:
                raise ValueError('missing, duplicated, encrypted or oversized input: '+name)
            with z.open(infos[0]) as f:
                data=f.read(limit+1)
            if len(data)>limit:raise ValueError('input exceeds read limit')
            return data
        status=json.loads(get('manual-status.json',32768,True).decode('utf-8-sig'))
        return classify(status,manifest,get('LDGFF7Stage.log',2*1024*1024,False))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('packet',type=Path)
    p.add_argument('--manifest',type=Path,required=True)
    a=p.parse_args()
    print(json.dumps(read_packet(a.packet,a.manifest),indent=2))
