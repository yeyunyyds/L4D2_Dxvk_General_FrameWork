import struct
import sys
from pathlib import Path
import tempfile

from ingest import HEADER, SIZE, analyze

def sample(count=2,present=1):
    b=bytearray(SIZE)
    HEADER.pack_into(b,0,present,1,2,7,30,31,4)
    for i,off in enumerate((32,584)):
        if i<count:
            struct.pack_into('<10I',b,off,1,64,64,97 if i==0 else 44,32+i,0,0,64,64,1)
            raw=struct.pack('<4e',1,.5,0,1) if i==0 else struct.pack('<4B',32,64,128,255)
            b[off+40:off+40+len(raw)*64]=raw*64
    return b

def tests(kit):
    with tempfile.TemporaryDirectory() as temp:
        p=Path(temp)
        page=p/'C16.bin'
        for count,expected in [(0,'no-completed-region'),(1,'one-sided'),(2,'pair-ready')]:
            page.write_bytes(sample(count))
            a=analyze(page,kit)
            assert (a['verdict'],a['verified_blobs'],a['host_run_authenticated'])==(expected,count,False),a
            if count==2:
                assert all(x['rect']==[28,28,8,8] and len(x['sha256'])==64 for x in a['geometry'])
        host=p/'LDGFHost.log'
        common='LDGF_C16_WINDOW_ARM device=1 generation=2 epoch=7 after_serial=3 present_uid=27 allowance=8\n'
        receipt='LDGF_F7_ASYNC_GPU_READY schema=1 device=1 generation=2 epoch=7 serial=4 stage_uid=30 present_uid={} copy_fenced=1 dxvk_return_fenced=1 original_present_ok=1\n'
        host.write_text(common+receipt.format(31))
        a=analyze(page,kit,host)
        assert a['verdict']=='pair-ready' and a['host_log_status']=='source-receipt-matched' and not a['host_run_authenticated']
        host.write_text(common+receipt.format(32))
        a=analyze(page,kit,host)
        assert a['verdict']=='host-log-conflict'
        host.write_text(common+receipt.format(31)+'LDGF_C16_WINDOW_ARM not-a-pair\n')
        a=analyze(page,kit,host)
        assert a['verdict']=='pair-with-unreadable-host-log'
        page.write_bytes(sample(0,-1))
        assert analyze(page,kit)['verdict']=='original-present-failed'
        def refused(data,reason_input):
            page.write_bytes(data)
            try:
                analyze(page,kit)
            except ValueError as e:
                assert str(e)==reason_input,e
            else:
                raise AssertionError(reason_input)
        refused(sample()[:-1],'incomplete-or-wrong-mailbox-size')
        b=sample(0); b[100]=1
        refused(b,'unpublished-row-not-zero')
        b=sample(2); b[32]=2
        refused(b,'invalid-row-publish-flag')
        b=sample(2); struct.pack_into('<I',b,584+16,30)
        refused(b,'published-row-invalid')
        b=sample(2); struct.pack_into('<I',b,16,32)
        refused(b,'invalid-original-present-identity')
        page.write_bytes(sample(2))
        tampered=p/'wrong-kit.zip'
        tampered.write_bytes(kit.read_bytes()+b'corrupt')
        try:
            analyze(page,tampered)
        except ValueError as e:
            assert str(e)=='different-field-kit'
        else:
            raise AssertionError('untrusted helper package')
    print('PASS: immutable real C16 field kit; complete, partial, no rows, bad publisher, bad identity, tampered kit, matching and conflicting logs.')

if __name__=='__main__':
    tests(Path(sys.argv[1]))
