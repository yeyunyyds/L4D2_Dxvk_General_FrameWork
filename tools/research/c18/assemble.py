"""Refresh the two diagnostic modules and Start-C16 entry from the pinned raw bin."""
import hashlib
import io
import json
from pathlib import Path
import sys
import zipfile
from summary import MODULE

# Exact user-selected pure-bin archive at 12fc60bb.
BASE_SHA256 = "a25b144c80e2a1df89c102266d30c48fe7e9a05316ee97b1f49afa3cf59577b3"

def assemble(base, f7, host, collector, build, out):
    # Parse the same bytes that were verified; do not reopen a mutable path.
    raw = Path(base).read_bytes()
    if hashlib.sha256(raw).hexdigest() != BASE_SHA256:
        raise ValueError('C18 base must be the pinned C16 pure-bin archive')
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        files={n:z.read(n) for n in z.namelist() if not n.endswith('/')}
    cmd=files['bin/Start-C16.cmd'].decode('ascii')
    original="Start-Process '.\\left4dead2.exe' -WorkingDirectory (Get-Location).Path;"
    if cmd.count(original)!=1:raise ValueError('unexpected launcher version')
    start=("$env:LDGF_C18_LAUNCH=[Guid]::NewGuid().ToString('N'); "
           "$start=[DateTime]::UtcNow.ToFileTimeUtc(); $pidHint=0; $ft=0; "
           "$launchStatus='start_failed'; "
           "try { $app="+original[:-1]+" -PassThru -ErrorAction Stop; "
           "$pidHint=$app.Id; $launchStatus='identity_unavailable'; "
           "$ft=$app.StartTime.ToUniversalTime().ToFileTimeUtc(); "
           "if($pidHint -gt 0 -and $ft -ge $start){$launchStatus='started'} "
           "} catch { Write-Host ('C18 launcher: '+$launchStatus) }; "
           "Start-Process '.\\bin\\LDGF-C18\\C18Summary.exe' -WorkingDirectory (Get-Location).Path "
           "-ArgumentList @('--game-pid',$pidHint,'--game-ft',$ft,'--start-ft',$start,"
           "'--launcher-status',$launchStatus) -ErrorAction Stop; "
           "if($launchStatus -ne 'started'){Write-Host 'C18: no verified game start; see bin C18 JSON.'; exit 2};")
    files['bin/Start-C16.cmd']=cmd.replace(original,start).encode('ascii')
    files[MODULE['f7']]=Path(f7).read_bytes()
    files[MODULE['host']]=Path(host).read_bytes()
    files['bin/LDGF-C18/C18Summary.exe']=Path(collector).read_bytes()
    meta=dict(build=build,expected={n:hashlib.sha256(b).hexdigest() for n,b in files.items()})
    files['bin/LDGF-C18/build.json']=json.dumps(meta,sort_keys=True).encode()
    with zipfile.ZipFile(out,'x',zipfile.ZIP_DEFLATED) as z:
        for n,b in files.items():z.writestr(n,b)
if __name__=='__main__':assemble(*sys.argv[1:])
