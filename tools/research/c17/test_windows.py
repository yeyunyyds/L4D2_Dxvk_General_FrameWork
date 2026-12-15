"""Exercise the packaged production collector using real Windows processes/mappings."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import threading
import uuid
import zipfile

from core import (Block, CONF, F7, HOST, HLOG, collect, overlay, recover,
                  choose_storage, scrub, sha, separate, state_write, prepare, verified_kit)

def write(p,data):
    p.parent.mkdir(parents=True,exist_ok=True)
    p.write_bytes(data)

def inventory(p):
    return {x.relative_to(p).as_posix():sha(x) for x in p.rglob('*') if x.is_file()}

def test():
    binary,archive=map(lambda x:Path(x).resolve(),sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix='c17-验证 空格-') as d:
        p=Path(d)
        src=p/'source'
        src.mkdir()
        game=src/'left4dead2.exe'
        shutil.copyfile(binary,game)
        write(src/'bin/engine.dll',b'engine')
        write(src/'left4dead2/bin/client.dll',b'client')
        write(src/CONF,b'original test bridge config\n')
        write(src/F7,b'LDGF_F7_PREHUD_CONFIG schema=1 enabled=1\nLDGF_F7_INTERNAL_READY hook=postcall\nLDGF_F7_PREHUD_HOOK schema=1 installed=1\n')
        write(src/HLOG,b'OLD HOST LOG SHOULD NOT LEAK\n')
        base=p/'work'; base.mkdir()
        results=p/'results'
        initial=inventory(src)
        # Identical path is refused before any launch, not after writes.
        out,res=collect(src,src,archive,results,print,threading.Event())
        assert res.get('state')=='blocked' and '重叠' in res['reason']
        out,res=collect(src,base,archive,results,print,threading.Event())
        assert res.get('state')=='blocked' and '指纹' in res['reason']
        assert inventory(src)==initial
        try:
            junction=src/'linked'
            import subprocess
            subprocess.run(['cmd','/c','mklink','/J',str(junction),str(base)],check=True,capture_output=True)
            try:
                prepare(src,base/'no-copy',{},fixture=True)
            except Block:
                assert not (base/'no-copy').exists()
            else:
                raise AssertionError('junction accepted')
        finally:
            if junction.exists():
                junction.rmdir()
        optional=src/'left4dead2/addons'
        outside=p/'unrelated'; outside.mkdir()
        write(outside/'not-to-read.txt',b'not silently copied')
        subprocess.run(['cmd','/c','mklink','/J',str(optional),str(outside)],check=True,capture_output=True)
        h=src/'copy-engine.dll'
        os.link(src/'bin/engine.dll',h)
        try:
            copy=base/'ordinary-copy'
            prepare(src,copy,{},fixture=True)
            assert not (copy/'left4dead2/addons').exists()
            assert not any(x.name=='not-to-read.txt' for x in copy.rglob('*'))
            for r in ('bin/engine.dll','copy-engine.dll'):
                assert not (copy/r).samefile(src/r) and (copy/r).stat().st_nlink==1
                assert sha(copy/r)==sha(src/r)
            assert not (copy/'copy-engine.dll').samefile(copy/'bin/engine.dll')
            dest=copy/'bin/local-hardlink'
            os.link(copy/'bin/engine.dll',dest)
            try:
                from core import safe
                safe(dest,'file')
            except Block as exc:
                assert exc.code=='destination-hard-link'
            else:
                raise AssertionError('writable hard link accepted')
            assert (src/'bin/engine.dll').read_bytes()==b'engine'
        finally:
            h.unlink()
            optional.rmdir()
        drive_parent=Path(os.environ['RUNNER_TEMP'])
        safe_place=drive_parent/('LDGF-C17-Test-'+uuid.uuid4().hex[:12])
        auto=choose_storage(src,base,safe_place,volumes=[])
        assert auto==safe_place,auto
        assert not (base/'journal.json').exists()
        alternate=choose_storage(src,base,base,volumes=[drive_parent])
        assert alternate.parent==drive_parent and alternate!=safe_place,alternate
        safe_place.rmdir()
        alternate.rmdir()
        bad=p/'bad.zip'; bad.write_bytes(archive.read_bytes()+b'trailing tamper')
        try:
            verified_kit(bad,p/'invalid')
        except Block:
            assert not (p/'invalid').exists()
        else:
            raise AssertionError('tampered package accepted')
        from unittest.mock import patch
        from core import alterations as original
        def fixture_overlay(kit,bundled):
            chosen=original(kit,bundled)
            chosen[HOST]=binary.read_bytes()
            return chosen
        with patch('core.alterations',fixture_overlay):
            for mode,want,count in [('success',{'pair-ready'},2),
                                      ('stale',{'bound-host-exited','redirect-or-game-exited'},0),
                                      ('early',{'bound-host-exited','bound-host-or-game-ended-during-read'},0),
                                      ('partial',{'one-sided'},1),
                                      ('success',{'pair-ready'},2)]:
                os.environ['C17_FIXTURE_MODE']=mode
                out,res=collect(src,base,archive,results,print,threading.Event(),fixture=True,timeout=16)
                print(mode,res)
                assert res['state'] in want and res.get('verified_blobs',0)==count,res
                assert res['restoration']=='restored',res
                assert inventory(src)==initial
                with zipfile.ZipFile(out) as z:
                    assert z.testzip() is None
                    assert json.loads(z.read('status.json'))==res
                    assert all(b'Sensitive' not in z.read(n) and b'OLD HOST LOG' not in z.read(n) 
                               for n in z.namelist() if n.endswith(('.log','.json')))
                    assert sum(n.endswith('.bin') for n in z.namelist())==count
        run=base/uuid.uuid4().hex; run.mkdir()
        prior=b'old exact config \r\n'
        write(run/'game'/CONF,prior)
        new={'bin/000-added.bin':b'new',CONF:b'overlay'}
        try:
            overlay(run,new,fault=1)
        except RuntimeError:
            pass
        assert (run/'game'/CONF).read_bytes()==b'overlay'
        try:
            recover(run,new,live=lambda _:True,keep=True)
        except Block:
            pass
        else:
            raise AssertionError('restore touched a running copy')
        recover(run,new,live=lambda _:False,keep=True)
        recover(run,new,live=lambda _:False,keep=True)
        assert sha(run/'game'/CONF)==hashlib.sha256(prior).hexdigest()
        assert not (run/'game/bin/000-added.bin').exists()
        assert inventory(src)==initial
    print('PASS: Windows controlled fixtures: paths, runtime identity, late mapping, stale/partial/early, privacy, recovery, repeated clean runs.')

if __name__=='__main__':
    test()
