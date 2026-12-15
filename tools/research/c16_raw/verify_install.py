"""Read-only C16 install/log triage. Never calls or changes the game."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import zipfile

KIT_SHA='68179c2ab5e759dff0837aadda8874c2766bd8efccab679b66d457eb845023b6'
BUILD='3cbeb78a0134db3360302bb4a7c747aaecb65ccf'
HOST='bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll'
CONF='bin/.l4d2bridge/bridge.conf'
PROFILE='bin/.l4d2bridge/HostPlugins/hostplugin.ini'
START=('LDGF_F7_CONTINUOUS_CONFIG','LDGF_F7_ASYNC_GPU_CONFIG','LDGF_C03_PREHUD_CONFIG','LDGF_C03_DISPLAY_RESIDUAL_CONFIG')
def sha(data): return hashlib.sha256(data).hexdigest()
def kit_bytes(p):
    with p.open('rb') as f:
        raw=f.read(12*1024*1024+1)
    if sha(raw)!=KIT_SHA: raise ValueError('unrecognized C16 package')
    return raw
def check_disk(root,package):
    with zipfile.ZipFile(io.BytesIO(kit_bytes(package))) as z:
        source=json.loads(z.read('MANIFEST.json'))
        if source.get('host_commit')!=BUILD: raise ValueError('unexpected Host build')
        expected={n.removeprefix('payload/'):v for n,v in source['bundled'].items() if n.startswith('payload/bin/')}
        expected[PROFILE]=sha(z.read('profiles/C16-capture-only.ini'))
    return check_expected(root,expected)

def check_expected(root,expected):
    results={}
    for rel,digest in expected.items():
        p=root/rel
        if not p.is_file():
            results[rel]='missing'
        elif not p.resolve().is_relative_to(root.resolve()):
            results[rel]='outside-game'
        elif rel==CONF:
            with p.open('r',encoding='utf-8-sig',errors='replace') as f:
                s=f.read(1024*1024)
            vals=re.findall(r'^\s*server\.plugins\s*=\s*([^\s#;]+)',s,re.I|re.M)
            # Other user settings need not match the bundle.
            results[rel]='ok' if [v.lower() for v in vals]==['true'] else 'plugins-not-uniquely-enabled'
        else:
            with p.open('rb') as f:
                results[rel]='ok' if hashlib.file_digest(f,'sha256').hexdigest()==digest else 'wrong-bytes'
    return results
def host_log(path):
    with path.open('rb') as f: data=f.read(8*1024*1024+1)
    if len(data)>8*1024*1024: raise ValueError('log exceeds safe read bound')
    tags={}
    for ln in data.decode('utf-8-sig',errors='replace').splitlines():
        words=ln.split()
        if words and words[0].startswith('LDGF_'):
            tags.setdefault(words[0],[]).append(words[1:])
    arm=len(tags.get('LDGF_C16_WINDOW_ARM',[]))
    seen=sum(k in tags for k in START)
    enabled=all(len(tags.get(k,[]))==1 and 'enabled=1' in tags[k][0] for k in START)
    sdk=any('official_fsr3=1' in x and 'private_output=1' in x for x in tags.get('LDGF_F7_SDK_OFFSCREEN',[]))
    return dict(state=('multiple-c16-windows' if arm>1 else 'c16-window-observed' if arm and enabled else
                       'c16-marker-with-unconfirmed-config' if arm else 'c16-config-ready-not-armed' if enabled else
                       'host-config-present-but-inactive-or-ambiguous' if seen else
                       'host-log-does-not-show-c16-config'),
                c16_windows=arm,c16_config_marker_types=seen,
                legacy_or_separate_offscreen_sdk_evidence=sdk,
                uploaded_log_authenticates_install=False,pixels_verified=False)
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--game',type=Path); ap.add_argument('--kit',type=Path)
    ap.add_argument('--host-log',type=Path)
    a=ap.parse_args()
    if bool(a.game)!=bool(a.kit) or not (a.game or a.host_log): ap.error('pass --game with --kit, --host-log, or both')
    result={}
    if a.game: result['disk']=check_disk(a.game,a.kit)
    if a.host_log: result['runtime_log']=host_log(a.host_log)
    print(json.dumps(result,indent=2))
if __name__=='__main__': main()
