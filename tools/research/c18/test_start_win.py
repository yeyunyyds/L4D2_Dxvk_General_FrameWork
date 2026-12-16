"""Exercise the packaged CMD and real companion on Windows, without a game."""
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
import time
from zipfile import ZipFile

NONCE=re.compile(r'[0-9a-f]{32}')

def no_launch(r, reason):
    assert r['source']=='runtime' and r['state']=='game_start_unverified', r
    assert r['launcher_status']==reason and not r['linked'], r
    assert r['observations']==0 and r['pixels']=='unexamined', r
    assert all(r[k] is None for k in ('first','first_failure','host_received','window')), r

def verify_win(package):
    with TemporaryDirectory(prefix='c18 launch ') as tmp:
        root=Path(tmp)
        with ZipFile(package) as archive:
            for name in ('bin/Start-C16.cmd','bin/LDGF-C18/C18Summary.exe'):
                target=root/name
                target.parent.mkdir(parents=True,exist_ok=True)
                target.write_bytes(archive.read(name))
        # Satisfy the CMD existence check, then let CreateProcess reject the image.
        # Deliberately omit build.json: launch-failure receipt must not need it.
        (root/'left4dead2.exe').write_bytes(b'not an executable')
        ran=subprocess.run(['cmd.exe','/d','/c',r'bin\Start-C16.cmd'],cwd=root,
                           input='\n',capture_output=True,text=True,errors='replace',timeout=90)
        assert 'no verified game start' in ran.stdout, (ran.stdout,ran.stderr)
        assert 'Enter a local map' not in ran.stdout, ran.stdout
        deadline=time.monotonic()+60
        while time.monotonic()<deadline:
            results=list((root/'bin').glob('C18-*.json'))
            if len(results)==1:
                try:
                    r=json.loads(results[0].read_text(encoding='utf-8'))
                except (OSError,ValueError):
                    pass
                else:
                    assert NONCE.fullmatch(r['launch'])
                    assert results[0].name=='C18-'+r['launch']+'.json'
                    no_launch(r,'start_failed')
                    break
            time.sleep(0.2)
        else:
            raise AssertionError('no C18 launch receipt written by packaged companion')
        # Explicit identity-loss handoff (e.g. starter exits before StartTime):
        # use the real executable and a second nonce to exclude any stale result.
        other='a'*32
        env=dict(os.environ,LDGF_C18_LAUNCH=other)
        p=subprocess.run([str(root/'bin/LDGF-C18/C18Summary.exe'),
                          '--game-pid','123','--game-ft','0','--start-ft','1',
                          '--launcher-status','identity_unavailable'],
                         cwd=root,env=env,timeout=75,check=True)
        r=json.loads((root/'bin'/('C18-'+other+'.json')).read_text(encoding='utf-8'))
        assert r['launch']==other
        no_launch(r,'identity_unavailable')
        prior=set((root/'bin').glob('C18-*.json'))
        root_dll=root/'d3d9.dll'
        sentinel=b'untouched root provider'
        root_dll.write_bytes(sentinel)
        conflict=subprocess.run(['cmd.exe','/d','/c',r'bin\Start-C16.cmd'],cwd=root,
                                input='\n',capture_output=True,text=True,errors='replace',timeout=80)
        assert 'root d3d9.dll present' in conflict.stdout, conflict.stdout
        assert 'Enter a local map' not in conflict.stdout and root_dll.read_bytes()==sentinel
        deadline=time.monotonic()+60
        while time.monotonic()<deadline:
            new=set((root/'bin').glob('C18-*.json'))-prior
            if len(new)==1:
                try:
                    stopped=json.loads(next(iter(new)).read_text(encoding='utf-8'))
                except (OSError,ValueError):
                    pass
                else:
                    no_launch(stopped,'root_d3d9_present')
                    break
            time.sleep(0.2)
        else:
            raise AssertionError('root conflict receipt missing')
        # One-file process can still own its image briefly after JSON flush.
        deadline=time.monotonic()+12
        while True:
            try:
                (root/'bin/LDGF-C18/C18Summary.exe').unlink()
                break
            except PermissionError:
                if time.monotonic()>=deadline:
                    raise
                time.sleep(0.1)
    print('PASS packaged CMD invalid-image, bounded root conflict and missing creation-time cases')

if __name__=='__main__':
    verify_win(sys.argv[1])
