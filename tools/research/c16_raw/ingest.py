"""Analyze one returned C16 bin-only page using the immutable field kit.

Never claims origin from an uploaded filename or mutually consistent Host IDs;
an optional Host log corroborates identifiers but cannot authenticate the run.
"""
import argparse
from contextlib import contextmanager
import hashlib
import importlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import zipfile

KIT_SHA='68179c2ab5e759dff0837aadda8874c2766bd8efccab679b66d457eb845023b6'
BUILD='3cbeb78a0134db3360302bb4a7c747aaecb65ccf'
SIZE=1136
HEADER=struct.Struct('<i5IQ')
HELPERS=('export.py','result_gate.py','check.py','trace_gate.py')
MAX_LOG=4*1024*1024

def digest(data):
    return hashlib.sha256(data).hexdigest()

def bounded(path,n):
    with path.open('rb') as f:
        out=f.read(n+1)
    if len(out)>n:
        raise ValueError('input-too-large')
    return out

@contextmanager
def helpers(kit, at):
    raw=bounded(kit,12*1024*1024)
    if digest(raw)!=KIT_SHA:
        raise ValueError('different-field-kit')
    import io
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        manifest=json.loads(z.read('MANIFEST.json'))
        assert manifest['host_commit']==BUILD
        for n in HELPERS:
            body=z.read('tools/'+n)
            assert digest(body)==manifest['bundled']['tools/'+n]
            (at/n).write_bytes(body)
    # Only import programs from the hash-pinned known field kit.
    names=[n[:-3] for n in HELPERS]
    saved={n:sys.modules.pop(n,None) for n in names}
    sys.path.insert(0,str(at))
    try:
        yield tuple(importlib.import_module(n) for n in names)
    finally:
        sys.path.pop(0)
        for n,old in saved.items():
            sys.modules.pop(n,None)
            if old is not None:
                sys.modules[n]=old

def analyze(page,kit,host_log=None,f7_log=None):
    data=bounded(page,SIZE)
    if len(data)!=SIZE:
        raise ValueError('incomplete-or-wrong-mailbox-size')
    present,device,generation,epoch,stage_uid,present_uid,serial=HEADER.unpack_from(data)
    if present not in (-1,1) or not all((device,generation,epoch,stage_uid,present_uid,serial)) or stage_uid>=present_uid:
        raise ValueError('invalid-original-present-identity')
    publish=[]
    for off,fmt in ((32,97),(584,44)):
        state,w,h,format_,event,*_=struct.unpack_from('<10I',data,off)
        if state not in (0,1):
            raise ValueError('invalid-row-publish-flag')
        if state==0 and any(data[off:off+552]):
            raise ValueError('unpublished-row-not-zero')
        if state and (present!=1 or w<8 or h<8 or format_!=fmt or event<present_uid):
            raise ValueError('published-row-invalid')
        publish.append(state)
    wire_hash=digest(data)
    with tempfile.TemporaryDirectory(prefix='c16-unpack-') as tmp:
        root=Path(tmp)
        with helpers(kit,root) as (ex,gate,_,trace):
            report=root/'report'
            ex.export(data,report,BUILD,wire_hash[:16],'host-private-snapshot')
            kept={}
            for name,p in [('host',host_log),('f7',f7_log)]:
                if p is not None:
                    dest=root/(name+'.log')
                    dest.write_bytes(bounded(p,MAX_LOG))
                    kept[name]=dest
            verdict=gate.classify(report/'manifest.jsonl')
            if 'host' in kept:
                try:
                    verdict=gate.classify(report/'manifest.jsonl',kept['host'])
                except (OSError,ValueError,KeyError,TypeError):
                    verdict['host_log_status']='malformed'
                    if verdict['verdict']=='pair-ready':
                        verdict['verdict']='pair-with-unreadable-host-log'
            if verdict['verified_blobs']!=sum(publish):
                raise ValueError('published-row-rejected-by-pinned-reader')
            coords=[{k:r.get(k) for k in ('stage','size','viewport','rect','channels','format','sha256','skip_reason')}
                    for r in map(json.loads,(report/'manifest.jsonl').read_text(encoding='utf-8').splitlines())]
            log_trace=None
            if 'host' in kept and 'f7' in kept:
                try:
                    out=trace.assess(trace.read_log(kept['f7']),trace.read_log(kept['host']))
                    log_trace=out['state']
                except (OSError,ValueError,KeyError,TypeError):
                    log_trace='malformed'
    result={k:verdict[k] for k in ('verdict','verified_blobs','host_log_status','host_run_authenticated',
                                  'game_tonemap_verified','hud_verified','generated_present_verified')}
    return dict(**result, source='returned-raw-file-origin-not-authenticated', wire_sha256=wire_hash,
                sources_cannot_be_certified_from_the_raw_file=True, producer_trace=log_trace,
                identity=dict(device=device,generation=generation,epoch=epoch,serial=serial,
                              stage_uid=stage_uid,present_uid=present_uid),
                geometry=coords)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('page',type=Path)
    for item in ('kit','host-log','f7-log'):
        p.add_argument('--'+item,type=Path,required=item=='kit')
    a=p.parse_args()
    try:
        result=analyze(a.page,a.kit,a.host_log,a.f7_log)
    except (ValueError,OSError,TypeError,KeyError) as exc:
        p.exit(2,json.dumps({'verdict':'invalid-evidence','reason':str(exc)},ensure_ascii=False)+'\n')
    print(json.dumps(result,ensure_ascii=False,indent=2,allow_nan=False))
    return 0 if result['verdict']=='pair-ready' else 3

if __name__=='__main__':
    sys.exit(main())
