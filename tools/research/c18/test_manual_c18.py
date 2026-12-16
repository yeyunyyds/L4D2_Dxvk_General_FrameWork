import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
import time
from zipfile import ZipFile

def main(cmdfile):
    with TemporaryDirectory(prefix='LDGF manual test ') as tmp:
        root=Path(tmp)
        bin=root/'bin'
        host=bin/'.l4d2bridge/L4D2Bridge64.exe'
        hlog=host.parent/'HostPlugins/LDGFHost.log'
        flog=bin/'neko/plugins/LDGFF7Stage.log'
        for log in (hlog,flog):
            log.parent.mkdir(parents=True,exist_ok=True)
            log.write_bytes((log.name+'\r\n').encode())
        (root/'left4dead2.exe').touch()
        cmd=bin/'Manual-C18.cmd'
        shutil.copyfile(cmdfile,cmd)
        env=dict(os.environ,LDGF_MANUAL_NO_PAUSE='1')
        def run_check(expected,host_pid=None):
            before=set(bin.glob('LDGF-Manual-*.zip'))
            p=subprocess.run(['cmd.exe','/d','/c',cmd.name],cwd=bin,env=env,
                             capture_output=True,text=True,errors='replace',timeout=25)
            assert p.returncode==0,(p.stdout,p.stderr)
            after=set(bin.glob('LDGF-Manual-*.zip'))-before
            packet,=after
            with ZipFile(packet) as z:
                report=json.loads(z.read('manual-status.json').decode('utf-8-sig'))
                assert report['sample']==expected,report
                assert not report['paired_launch_proven']
                assert z.read(hlog.name)==hlog.read_bytes()
                assert z.read(flog.name)==flog.read_bytes()
                if host_pid:
                    data=z.read('C16-Manual.bin')
                    assert len(data)==1136 and report['rows']==2 and report['host_pid']==host_pid
                    assert report['capture_sha256']==hashlib.sha256(data).hexdigest()
                else:
                    assert 'C16-Manual.bin' not in z.namelist() and report['rows']==0
        run_check('host_not_found')
        src=root/'host.cs'
        src.write_text('''using System; using System.IO; using System.IO.MemoryMappedFiles;
using System.Diagnostics; using System.Threading;
class Host { static void Main(string[] a) {
using(var m=MemoryMappedFile.CreateNew(@"Local\\LDGF-C16-"+Process.GetCurrentProcess().Id,1136))
using(var v=m.CreateViewAccessor()) {
v.Write(32,1); v.Write(584,1); v.Write(0,1); File.WriteAllText(a[0],"ready"); Thread.Sleep(35000);
} } }'''.replace('Local\\\\','Local\\'))
        csc=Path(os.environ['WINDIR'])/'Microsoft.NET/Framework64/v4.0.30319/csc.exe'
        subprocess.run([str(csc),'/nologo','/target:exe','/out:'+str(host),str(src)],check=True)
        ready=root/'ready'
        p=subprocess.Popen([str(host),str(ready)],cwd=root)
        try:
            end=time.monotonic()+10
            while not ready.exists() and time.monotonic()<end:
                time.sleep(.1)
            assert ready.exists()
            run_check('two_rows',p.pid)
        finally:
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=8)
        print('PASS exact CMD: logs-only without Host; two-row read-only live mailbox export with matched PID')
if __name__=='__main__': main(Path(sys.argv[1]).resolve())
