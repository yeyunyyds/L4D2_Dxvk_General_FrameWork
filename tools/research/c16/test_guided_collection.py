"""Windows smoke test: real CIM process identity plus existing-log ZIP handling."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import zipfile

from collect import fresh, host_rows, matching_pid, report

with tempfile.TemporaryDirectory() as directory:
    root=Path(directory)
    fake=root/'L4D2Bridge64.exe'
    other=root/'other'
    other.mkdir()
    wrong=other/fake.name
    system=Path(os.environ['WINDIR'])/'System32'/'PING.EXE'
    shutil.copy2(system,fake)
    shutil.copy2(system,wrong)
    start=time.time_ns()
    first=subprocess.Popen([str(fake),'-n','20','127.0.0.1'],stdout=subprocess.DEVNULL)
    second=subprocess.Popen([str(wrong),'-n','20','127.0.0.1'],stdout=subprocess.DEVNULL)
    try:
        entries=host_rows()
        direct=matching_pid(entries,fake,start//1_000_000-500)
        assert direct==first.pid, entries
        assert matching_pid(entries,wrong,start//1_000_000-500)==second.pid
        assert matching_pid(entries,fake,start//1_000_000+60000) is None
        assert matching_pid(entries+entries,fake,start//1_000_000-500) is None
    finally:
        for process in (first,second):
            process.terminate()
            process.wait(timeout=10)
    p=root/'sample.log'
    p.write_bytes(b'LDGF_C16_WINDOW_ARM sample\n')
    os.utime(p,ns=(start,start))
    assert not fresh(p,start+1) and fresh(p,start).startswith(b'LDGF')
    capture=root/'C16-first'
    capture.mkdir()
    (capture/'manifest.jsonl').write_text('synthetic content')
    out=root/'evidence.zip'
    report(out,b'',fresh(p,start),capture,'test-only')
    with zipfile.ZipFile(out) as z:
        assert set(z.namelist())=={'collection-status.txt','LDGFHost.log','C16-first/manifest.jsonl'}
        assert z.read('LDGFHost.log').startswith(b'LDGF')
    try:
        report(out,b'',b'',capture,'must not overwrite')
    except FileExistsError:
        pass
    else:
        raise AssertionError('existing ZIP overwritten')
print('PASS: actual Win32/CIM path and creation check; stale logs refused; ZIP retains partial evidence')
