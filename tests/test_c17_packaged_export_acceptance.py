"""Exact shipped C16 exporter negative controls on Windows, not a C17 collector."""
import json
import mmap
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import zipfile

kit=Path(sys.argv[1])
sys.path.insert(0,str(kit/'tools'))
from export import HEADER, PAGE, read_live
from result_gate import classify

commit=json.loads((kit/'MANIFEST.json').read_text(encoding='utf-8'))['host_commit']
pid=os.getpid()

def invoke(out, wait=0):
    return subprocess.run([sys.executable,str(kit/'tools/export.py'),'--pid',str(pid),
                           '--wait-ms',str(wait),'--out',str(out),'--build',commit,
                           '--session','same-numbers-are-not-live-proof'],
                          capture_output=True,text=True,timeout=12)

def fixture(n):
    b=bytearray(PAGE)
    HEADER.pack_into(b,0,1,1,2,7,30,31,4)
    for i in range(2):
        off=HEADER.size+i*552
        struct.pack_into('<10I',b,off,int(i<n),64,64,97 if i==0 else 44,32+i,0,0,64,64,1)
        raw=struct.pack('<4e',1,.5,0,1) if i==0 else struct.pack('<4B',32,64,128,255)
        b[off+40:off+40+len(raw)*64]=raw*64
    return b

with tempfile.TemporaryDirectory() as temp:
    p=Path(temp)
    # Production CLI must not confuse a bounded wait on mapped rows with a
    # wait for a mailbox object that does not yet exist.
    no_mapping=invoke(p/'not-open',2000)
    assert no_mapping.returncode != 0 and not (p/'not-open').exists(),no_mapping.stdout+no_mapping.stderr
    with mmap.mmap(-1,PAGE,tagname=f'Local\\LDGF-C16-{pid}') as mapping:
        for n,status in [(0,'no-completed-region'),(1,'one-sided')]:
            mapping[:]=fixture(n)
            out=p/f'part{n}'
            r=invoke(out)
            assert r.returncode==0,r.stdout+r.stderr
            checked=classify(out/'manifest.jsonl')
            assert (checked['verdict'],checked['verified_blobs'])==(status,n),checked
        def publish_second():
            full=fixture(2)
            mapping[588:]=full[588:]
            struct.pack_into('<I',mapping,584,1)
        timer=threading.Timer(.1,publish_second)
        timer.start()
        try:
            snap=read_live(pid,2000)
        finally:
            timer.join()
        assert snap==fixture(2)
        out=p/'two'
        r=invoke(out)
        assert r.returncode==0,r.stdout+r.stderr
        fake=p/'identity-same-but-synthetic.log'
        fake.write_text('LDGF_C16_WINDOW_ARM device=1 generation=2 epoch=7 after_serial=3 present_uid=27 allowance=8\n'
                        'LDGF_F7_ASYNC_GPU_READY schema=1 device=1 generation=2 epoch=7 '
                        'serial=4 stage_uid=30 present_uid=31 copy_fenced=1 dxvk_return_fenced=1 original_present_ok=1\n')
        verdict=classify(out/'manifest.jsonl',fake)
        assert (verdict['verdict'],verdict['host_log_status'],verdict['host_run_authenticated']) == (
                'pair-ready','source-receipt-matched',False),verdict
print('Windows packaged exporter controls pass: no object, zero/one rows, late row, unauthenticated matching fixtures.')
