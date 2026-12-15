"""Refresh the two diagnostic modules and Start-C16 entry from the pinned raw bin."""
import hashlib
import json
from pathlib import Path
import sys
import zipfile
from summary import MODULE

def assemble(base, f7, host, collector, build, out):
    with zipfile.ZipFile(base) as z:
        files={n:z.read(n) for n in z.namelist() if not n.endswith('/')}
    cmd=files['bin/Start-C16.cmd'].decode('ascii')
    original="Start-Process '.\\left4dead2.exe' -WorkingDirectory (Get-Location).Path;"
    if cmd.count(original)!=1:raise ValueError('unexpected launcher version')
    start=("$env:LDGF_C18_LAUNCH=[Guid]::NewGuid().ToString('N'); "
           "$start=[DateTime]::UtcNow.ToFileTimeUtc(); $app="+original[:-1]+" -PassThru; "
           "$ft=$app.StartTime.ToUniversalTime().ToFileTimeUtc(); "
           "Start-Process '.\\bin\\LDGF-C18\\C18Summary.exe' -WorkingDirectory (Get-Location).Path "
           "-ArgumentList @('--game-pid',$app.Id,'--game-ft',$ft,'--start-ft',$start);")
    files['bin/Start-C16.cmd']=cmd.replace(original,start).encode('ascii')
    files[MODULE['f7']]=Path(f7).read_bytes()
    files[MODULE['host']]=Path(host).read_bytes()
    files['bin/LDGF-C18/C18Summary.exe']=Path(collector).read_bytes()
    meta=dict(build=build,expected={n:hashlib.sha256(b).hexdigest() for n,b in files.items()})
    files['bin/LDGF-C18/build.json']=json.dumps(meta,sort_keys=True).encode()
    with zipfile.ZipFile(out,'x',zipfile.ZIP_DEFLATED) as z:
        for n,b in files.items():z.writestr(n,b)
if __name__=='__main__':assemble(*sys.argv[1:])
