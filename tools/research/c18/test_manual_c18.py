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
        def run_check(expected,host_pid=None,large=False):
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
                payload=z.read(flog.name)
                if large:
                    stats=report['inputs'][flog.name]
                    assert stats['layout']=='head_and_tail' and not stats['tail_only'],stats
                    assert len(payload)==stats['bytes'] and len(payload)<=2097152
                    assert payload.startswith(b'LDGF_C18_START synthetic\r\nLDGF_C18_SEND first\r\n')
                    assert b'\nLDGF_MANUAL_MIDDLE_OMITTED\n' in payload
                    assert payload.endswith(b'LDGF_F7_STATS last_complete\r\n')
                    assert b'PARTIAL END' not in payload and b'MIDDLE_ONLY' not in payload
                else:
                    assert payload==flog.read_bytes()
                if host_pid:
                    data=z.read('C16-Manual.bin')
                    assert len(data)==1136 and report['rows']==2 and report['host_pid']==host_pid
                    assert report['capture_sha256']==hashlib.sha256(data).hexdigest()
                else:
                    assert 'C16-Manual.bin' not in z.namelist() and report['rows']==0
                assert b'PRIVATE-ARG-SENTINEL' not in z.read('manual-status.json')
                return report
        assert run_check('host_not_found')['steam_route']['state']=='game_not_found'
        small=flog.read_bytes()
        times=17000
        section=b'a'*79+b'\r\n'
        flog.write_bytes(b'LDGF_C18_START synthetic\r\nLDGF_C18_SEND first\r\n'
                         +section*times+b'MIDDLE_ONLY\r\n'+section*times
                         +b'LDGF_F7_STATS last_complete\r\nPARTIAL END')
        run_check('host_not_found',large=True)
        flog.write_bytes(small)
        # Exercise the exact helper used by the CMD, without loading arbitrary modules.
        helpers=root/'helpers.ps1'
        helper_lines=[line[5:] for line in cmd.read_text().splitlines() if line.startswith('::PS ')]
        first=helper_lines.index('function Get-RouteFlags([string]$commandLine) {')
        last=helper_lines.index('function Collect-SteamRoute {')
        helper_test=r"""
$f=Get-RouteFlags '"C:\Games Folder\left4dead2.exe" +name "Cloud -vulkan sample" "-WINDOWED"'
if($f.vulkan -or $f.insecure -or !$f.windowed){throw 'quoted data mistaken for flag'}
$f=Get-RouteFlags '"C:\Games Folder\left4dead2.exe" "-VULKAN" -insecure'
if(!$f.vulkan -or !$f.insecure -or $f.windowed){throw 'standalone argv token missed'}
$base='C:\Games Folder\L4D2'
$bin=Join-Path $base 'bin'
if((Get-RouteLocation "$bin\dxvk_d3d9.dll" $bin $base $env:windir) -ne 'game_bin'){throw 'direct bin'}
if((Get-RouteLocation "$bin\legacy\dxvk_d3d9.dll" $bin $base $env:windir) -ne 'game_bin_subdir'){throw 'subdirectory'}
if((Get-RouteLocation "$base\bin2\dxvk_d3d9.dll" $bin $base $env:windir) -ne 'outside_game'){throw 'prefix sibling'}
if((Get-RouteLocation "$base\d3d9.dll" $bin $base $env:windir) -ne 'game_root'){throw 'game root'}
"""
        helpers.write_text("$ErrorActionPreference='Stop'\n"+'\n'.join(helper_lines[first:last])+helper_test,
                           encoding='utf-8')
        subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',
                        '& ([ScriptBlock]::Create([IO.File]::ReadAllText($env:LDGF_HELPER_TEST)))'],check=True,timeout=25,env=dict(env,LDGF_HELPER_TEST=str(helpers)))
        src=root/'host.cs'
        src.write_text('''using System; using System.IO; using System.IO.MemoryMappedFiles;
using System.Diagnostics; using System.Threading; using System.Runtime.InteropServices;
class Host { 
[DllImport("kernel32.dll", CharSet=CharSet.Unicode)]
static extern IntPtr LoadLibrary(string name);
static void Main(string[] a) {
if (a.Length>1) {
 if (LoadLibrary(Path.Combine(Environment.SystemDirectory,"d3d9.dll"))==IntPtr.Zero) Environment.Exit(9);
 File.WriteAllText(a[0],"ready"); Thread.Sleep(35000); return;
}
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
        game=root/'left4dead2.exe'
        subprocess.run([str(csc),'/nologo','/target:exe','/platform:x86','/out:'+str(game),str(src)],check=True)
        game_ready=root/'game-ready'
        args=[str(game),str(game_ready),'-vulkan','-windowed','PRIVATE-ARG-SENTINEL']
        game_proc=subprocess.Popen(args,cwd=root)
        try:
            end=time.monotonic()+10
            while not game_ready.exists() and time.monotonic()<end:
                time.sleep(.1)
            assert game_ready.exists(),game_proc.poll()
            route=run_check('host_not_found')['steam_route']
            assert route['state']=='game_identity_verified' and route['game_pid']==game_proc.pid,route
            assert route['flags_state']=='observed',route
            assert route['flags_evidence']=='windows_argv_tokens'
            assert route['module_location_evidence']=='exact_parent_v2'
            assert route['flags']=={'vulkan':True,'insecure':False,'windowed':True},route
            assert route['modules_state']=='observed',route
            assert any(m['name'].lower()=='d3d9.dll' and m['location']=='windows_system'
                       for m in route['modules']),route
            assert not route['actual_device_owner_proven']
        finally:
            if game_proc.poll() is None:
                game_proc.terminate()
            game_proc.wait(timeout=8)
        print('PASS native CMD: logs-only, two-row mailbox, x86 game flags and read-only module inventory')
if __name__=='__main__': main(Path(sys.argv[1]).resolve())
