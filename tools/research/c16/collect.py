"""One-command C16 launch and collection for an already prepared test copy.

Run from the extracted candidate folder (Python 3.11+):
    py -3 tools/collect.py --game D:\\L4D2-test --stable D:\\OriginalL4D2
Does not install, overwrite, restore, close or upload anything. Enter one map.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time
import zipfile

from export import export, read_live


HOST = 'bin/.l4d2bridge/L4D2Bridge64.exe'
F7LOG = 'bin/neko/plugins/LDGFF7Stage.log'
HOSTLOG = 'bin/.l4d2bridge/HostPlugins/LDGFHost.log'
LIMIT = 4 * 1024 * 1024


def _windows_log_api():
    from ctypes import WinDLL
    from ctypes import wintypes as w
    k=WinDLL('kernel32',use_last_error=True)
    k.CreateFileW.argtypes=[w.LPCWSTR,w.DWORD,w.DWORD,w.LPVOID,w.DWORD,w.DWORD,w.HANDLE]
    k.CreateFileW.restype=w.HANDLE
    k.GetFileType.argtypes=[w.HANDLE]
    k.GetFileType.restype=w.DWORD
    k.CloseHandle.argtypes=[w.HANDLE]
    k.CloseHandle.restype=w.BOOL
    return k


def _open_shared_log(path):
    import ctypes as c
    import msvcrt
    k=_windows_log_api()
    # Let the writer keep its read/write/delete sharing. This does not bypass
    # its access rules. The same handle is used for timestamp and bytes.
    handle=k.CreateFileW(str(path),0x80000000,7,None,3,0x80,None)
    if handle==c.c_void_p(-1).value:
        raise c.WinError(c.get_last_error())
    try:
        if k.GetFileType(handle)!=1:
            return None
        fd=msvcrt.open_osfhandle(handle,os.O_RDONLY|os.O_BINARY)
        handle=None
        try:
            return os.fdopen(fd,'rb')
        except BaseException:
            os.close(fd)
            raise
    finally:
        if handle is not None:
            k.CloseHandle(handle)


def fresh(path, started_ns):
    if not path.is_file():
        return b''
    try:
        f=_open_shared_log(path) if os.name=='nt' else path.open('rb')
        if f is None:
            return b''
        with f:
            if os.fstat(f.fileno()).st_mtime_ns < started_ns:
                return b''
            return f.read(LIMIT)
    except OSError as err:
        if isinstance(err,FileNotFoundError) or getattr(err,'winerror',None) in (2,3):
            return b''
        raise


def matching_pid(rows, expected, started_ms):
    exact = []
    for item in rows:
        exe, when, pid = (item.get(k) for k in ('exe','started','pid'))
        if (isinstance(exe,str) and type(when) is int and when >= started_ms and
                type(pid) is int and pid > 0 and
                os.path.normcase(os.path.abspath(exe)) == os.path.normcase(str(expected))):
            exact.append(pid)
    return exact[0] if len(exact) == 1 else None


def host_rows():
    script = ("@(Get-CimInstance Win32_Process -Filter \"Name='L4D2Bridge64.exe'\" |"
              " ForEach-Object { [pscustomobject]@{pid=[int]$_.ProcessId; exe=$_.ExecutablePath;"
              " started=[long]([DateTimeOffset]$_.CreationDate).ToUnixTimeMilliseconds()} })"
              " | ConvertTo-Json -Compress")
    reply=subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',
                          '[Console]::OutputEncoding=[Text.Encoding]::UTF8; '+script],
                         capture_output=True,encoding='utf-8',errors='replace',check=True,timeout=10)
    parsed=json.loads(reply.stdout.strip() or '[]')
    return [parsed] if isinstance(parsed,dict) else parsed


def validate_installed(kit, game, stable):
    from preflight import check_destinations, check_game, check_kit, sha
    bundled=check_kit(kit)
    check_destinations(game,bundled)
    check_game(game,stable)
    for name, expected in bundled.items():
        if not name.startswith('payload/') or name.endswith(('/bridge.conf','/hostplugin.ini')):
            continue
        if sha(game/name.removeprefix('payload/')) != expected:
            raise ValueError('different or missing test component: '+name)
    base=game/'bin/.l4d2bridge'
    settings=[line.split('#',1)[0].replace(' ','').replace('\t','').strip().lower()
              for line in (base/'bridge.conf').read_text(encoding='utf-8-sig').splitlines()]
    if [line for line in settings if line.startswith('server.plugins=')]!=['server.plugins=true']:
        raise ValueError('test bridge.conf must have exactly one server.plugins = True')
    if sha(base/'HostPlugins/hostplugin.ini') != sha(kit/'profiles/C16-capture-only.ini'):
        raise ValueError('test hostplugin.ini must be the exact capture-only profile')
    man=json.loads((kit/'MANIFEST.json').read_text(encoding='utf-8'))
    return man.get('host_commit', man['overlay_commit'])


def report(out, f7, host, capture, status):
    with zipfile.ZipFile(out,'x',zipfile.ZIP_DEFLATED) as z:
        z.writestr('collection-status.txt',status+'\nLocal logs may contain machine paths.\n'
                   'Log prefix limited to 4 MiB each. No upload performed.\n')
        for name,blob in (('LDGFF7Stage.log',f7),('LDGFHost.log',host)):
            if blob: z.writestr(name,blob)
        if capture.is_dir():
            for p in sorted(capture.iterdir()):
                if p.is_file(): z.write(p,'C16-first/'+p.name)


def start(args):
    if os.name != 'nt':
        raise ValueError('This collector is for Windows only')
    kit=Path(__file__).resolve().parents[1]
    commit=validate_installed(kit,args.game,args.stable)
    game=args.game.resolve(strict=True)
    if host_rows():
        raise ValueError('Close existing L4D2 Bridge Hosts before collecting')
    if args.out.exists():
        raise ValueError('Output already exists. Pick a fresh ZIP name.')
    start_ns=time.time_ns()
    env={**os.environ,'LDGF_F7_CONTINUOUS':'1','LDGF_F7_PREHUD':'1'}
    app=subprocess.Popen([str(game/'left4dead2.exe')],cwd=game,env=env)
    print('Enter one local map. Leave this window open. Press Ctrl+C to save any fresh logs.',flush=True)
    deadline=time.monotonic()+120
    f7=host=b''
    status='No matched capture window within 120 seconds.'
    with tempfile.TemporaryDirectory() as tmp:
        capture=Path(tmp)/'C16-first'
        try:
            while time.monotonic()<deadline:
                f7,host=(fresh(game/k,start_ns) for k in (F7LOG,HOSTLOG))
                if app.poll() is not None:
                    status='Launched test game exited or Steam redirected it. No export attempted.'
                    break
                if (b'LDGF_F7_INTERNAL_READY ' in f7 and
                    any(line.startswith(b'LDGF_F7_PREHUD_CONFIG ') and b'enabled=1' in line.split() for line in f7.splitlines()) and
                    any(line.startswith(b'LDGF_F7_PREHUD_HOOK ') and b'installed=1' in line.split() for line in f7.splitlines()) and
                    b'LDGF_C16_WINDOW_ARM ' in host):
                    pid=matching_pid(host_rows(),game/HOST,start_ns//1_000_000)
                    if pid:
                        export(read_live(pid,2000),capture,commit,'c16-first','host-private-snapshot')
                        status='Export complete (possibly partial); inspect manifest, not an acceptance verdict.'
                        break
                time.sleep(0.75)
        except KeyboardInterrupt:
            status='Stopped by user. Export may be absent or partial.'
        except (OSError,ValueError,subprocess.SubprocessError) as e:
            status=f'Export stopped: {e}'
        f7,host=(fresh(game/k,start_ns) for k in (F7LOG,HOSTLOG))
        report(args.out,f7,host,capture,status)
    print(status, 'ZIP:', args.out.resolve())


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--game',required=True,type=Path)
    p.add_argument('--stable',required=True,type=Path)
    p.add_argument('--out',type=Path,default=Path('C16-first.zip'))
    try:
        start(p.parse_args())
    except (ValueError,OSError,subprocess.SubprocessError) as e:
        p.exit(2, f'BLOCK: {e}\n')
