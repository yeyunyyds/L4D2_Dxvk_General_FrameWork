"""Repackage a pinned C16 field kit after a new Host build. Research only."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

OLD = 'dae51fb199c28064dff6201b53b1d7939a0aee8f'
HOST = 'payload/bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll'
TOOLS = 'tools/research/c16'

def digest(data):
    return hashlib.sha256(data).hexdigest()

def consume(path):
    with zipfile.ZipFile(path) as z:
        files = {}
        for name in z.namelist():
            p = PurePosixPath(name)
            if (p.is_absolute() or any(s in ('.','..','') for s in name.split('/')) or
                    ':' in name or chr(92) in name or name.casefold() in files):
                raise ValueError(f'unsafe or duplicate path: {name}')
            files[name.casefold()] = (name, z.read(name))
        return dict(files.values())

def kit(args):
    if not re.fullmatch('[0-9a-f]{40}',args.commit) or args.commit == OLD:
        raise ValueError('invalid new Host commit')
    files = consume(args.original)
    meta = json.loads(files.pop('MANIFEST.json'))
    files.pop('SHA256SUMS.txt')
    assert meta['overlay_commit']==OLD and meta['capture_default_on'] is False
    assert meta['game_validated'] is False and meta['generated_present_proven'] is False
    if {k:digest(v) for k,v in files.items()} != meta['bundled']:
        raise ValueError('original kit bundle mismatch')
    preserved = {k:digest(v) for k,v in files.items() if k.startswith('payload/') and k!=HOST}
    files = {k:v for k,v in files.items() if not k.startswith('offline-loader-proof/')}
    new = args.host.read_bytes()
    if not new.startswith(b'MZ') or b'LDGF_C16_WINDOW_ARM' not in new or new == files[HOST]:
        raise ValueError('unexpected Host component')
    files[HOST] = new
    assert {k:digest(v) for k,v in files.items() if k.startswith('payload/') and k!=HOST} == preserved
    def read(root,name): return (Path(root)/TOOLS/name).read_bytes()
    files['tools/export.py']=read('export-source','export.py')
    preflight=read('guard-source','preflight.py')
    needle=b"data['overlay_commit'] != OVERLAY or"
    assert preflight.count(needle)==1
    files['tools/preflight.py']=preflight.replace(needle,needle+b"\n            data.get('host_commit') != '"+args.commit.encode()+b"' or")
    for name in ('check.py','trace_gate.py','result_gate.py'):
        data=read('reader-source',name)
        if name=='result_gate.py':
            assert data.count(OLD.encode())==1
            data=data.replace(OLD.encode(),args.commit.encode())
        files['tools/'+name]=data
    docs=files['FIRST-FIELD-TEST.md'].replace(OLD.encode(),args.commit.encode())
    docs=docs.replace(b'--pid HOST_PID --build', b'--pid HOST_PID --wait-ms 2000 --build')
    files['FIRST-FIELD-TEST.md']=docs
    files['README.txt']=(b'C16 consolidated research candidate, default off. Read FIRST-FIELD-TEST.md.\n'
                        b'Pinned Bridge/DXVK and F7 producer preserved; patched Host and offline tools only.\n'
                        b'No game files, L4N loader, native frame generation or in-game validation.\n')
    meta.update(host_commit=args.commit, f7_producer_commit=OLD,
                field_kit='consolidated capture-only research candidate; no game validated')
    meta['bundled']={k:digest(v) for k,v in sorted(files.items())}
    files['MANIFEST.json']=(json.dumps(meta,sort_keys=True,indent=2)+'\n').encode()
    files['SHA256SUMS.txt']=''.join(f'{digest(v)}  {k}\n' for k,v in sorted(files.items())).encode()
    args.out.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(args.out,'w',zipfile.ZIP_DEFLATED) as z:
        for name,data in sorted(files.items()):
            z.writestr(name,data)
    args.unpack.mkdir()
    with zipfile.ZipFile(args.out) as z:
        z.extractall(args.unpack)
    py=args.unpack/'tools/preflight.py'
    spec=importlib.util.spec_from_file_location('candidate_guard',py)
    mod=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    mod.check_kit(args.unpack)
    Path('runtime-identity.txt').write_text(meta['bridge_build_id'],encoding='ascii')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('original','host','out','unpack'):
        p.add_argument('--'+name,required=True,type=Path)
    p.add_argument('--commit',required=True)
    kit(p.parse_args())
