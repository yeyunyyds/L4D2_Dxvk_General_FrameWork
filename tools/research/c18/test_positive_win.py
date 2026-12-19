"""Native positive CMD integration using synthetic producer and Host processes."""
import ctypes
from ctypes import wintypes
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import time
from tempfile import TemporaryDirectory
from zipfile import ZipFile
from bind_capture import check

MODULES={
    'f7':'bin/neko/plugins/LDGFF7Stage.dll',
    'host':'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll',
}
LOGS={
    'f7':'bin/neko/plugins/LDGFF7Stage.log',
    'host':'bin/.l4d2bridge/HostPlugins/LDGFHost.log',
}

def read_report(root):
    end=time.monotonic()+65
    while time.monotonic()<end:
        reports=list((root/'bin').glob('C18-*.json'))
        if len(reports)==1:
            try:
                return reports[0],json.loads(reports[0].read_text(encoding='utf-8'))
            except (OSError,ValueError):
                pass
        time.sleep(0.1)
    raise AssertionError('no complete C18 report from the packaged companion')

def wait_exit(pid):
    api=ctypes.WinDLL('kernel32',use_last_error=True)
    api.OpenProcess.argtypes=(wintypes.DWORD,wintypes.BOOL,wintypes.DWORD)
    api.OpenProcess.restype=wintypes.HANDLE
    api.WaitForSingleObject.argtypes=(wintypes.HANDLE,wintypes.DWORD)
    api.WaitForSingleObject.restype=wintypes.DWORD
    api.CloseHandle.argtypes=(wintypes.HANDLE,)
    handle=api.OpenProcess(0x00100000,False,pid)  # SYNCHRONIZE only
    if not handle:
        assert ctypes.get_last_error()==87  # process already gone
        return
    try:
        assert api.WaitForSingleObject(handle,8000)==0
    finally:
        api.CloseHandle(handle)

def verify(package):
    with TemporaryDirectory(prefix='c18 positive test ') as tmp:
        root=Path(tmp)
        with ZipFile(package) as archive:
            # Check the shipped bytes before replacing the Host with the fixture.
            manifest='bin/LDGF-C18/build.json'
            expected=json.loads(archive.read(manifest))['expected']
            names=archive.namelist()
            assert len(names)==len(set(names))
            assert set(names)==set(expected)|{manifest}
            assert set(MODULES.values())|{'bin/Start-C16.cmd','bin/LDGF-C18/C18Summary.exe'} <= set(expected)
            for name,digest in expected.items():
                assert hashlib.sha256(archive.read(name)).hexdigest()==digest, name
            print('Verified packaged C18 hashes:',len(expected),flush=True)
            archive.extractall(root)
        code=Path(__file__).with_name('c18_launch_fixture.cs').resolve()
        csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
        game=root/'left4dead2.exe'
        subprocess.run([str(csc),'/nologo','/target:exe','/out:'+str(game),str(code)],
                       check=True,timeout=40)
        host=root/'bin/.l4d2bridge/L4D2Bridge64.exe'
        shutil.copyfile(game,host)  # fixture only; never modify the packaged ZIP
        env=dict(os.environ)
        for role,name in MODULES.items():
            env['C18_FIXTURE_'+role.upper()]=hashlib.sha256((root/name).read_bytes()).hexdigest()
        ran=subprocess.run(['cmd.exe','/d','/c',r'bin\Start-C16.cmd'],cwd=root,
                           env=env,input='\n',capture_output=True,text=True,
                           errors='replace',timeout=85)
        assert 'Saved rows:' in ran.stdout, (ran.stdout,ran.stderr)
        report_path,report=read_report(root)
        nonce=report['launch']
        assert re.fullmatch(r'[0-9a-f]{32}',nonce) and report_path.name=='C18-'+nonce+'.json'
        assert report['linked'] and report['state']=='sent_received' and report['end']=='observed', report
        assert report['window'] and report['host_received'] and report['pixels']=='unexamined'
        assert report['first']['serial']=='9' and report['first']['epoch']=='3'
        for role,relpath in LOGS.items():
            first=(root/relpath).read_text().splitlines()[0]
            marker=dict(field.split('=',1) for field in first.split()[1:])
            record=report['endpoints'][role]
            assert marker['launch']==record['launch']==nonce
            assert marker['created_ft']==record['created_ft'] and int(marker['pid'])==record['pid']
            assert record['instance_verified'] and record['build_match']
        endpoints=report['endpoints']
        assert endpoints['f7']['pid']!=endpoints['host']['pid']
        wait_exit(endpoints['host']['pid'])
        wait_exit(endpoints['f7']['pid'])
        stage,=list((root/'bin').glob('C16-*.bin'))
        assert stage.name=='C16-'+nonce+'.bin'
        bound=check(report_path,stage)
        assert bound['same_capture_session'] and bound['rows']==2 and not bound['pixels_verified'], bound
        data=stage.read_bytes()
        assert len(data)==1136 and all(struct.unpack_from('<i',data,i)[0]==1 for i in (0,32,584))
        # PyInstaller's one-file parent can still own the executable after JSON flush.
        # Wait for this exact fixture file to unlock, without touching other processes.
        collector=root/'bin/LDGF-C18/C18Summary.exe'
        deadline=time.monotonic()+12
        while True:
            try:
                collector.unlink()
                break
            except PermissionError:
                if time.monotonic()>=deadline:
                    raise
                time.sleep(0.1)
    print('PASS packaged CMD, real Win32 identities and inherited nonce, synthetic paired receipts and C16 export')

if __name__=='__main__':
    verify(sys.argv[1])
