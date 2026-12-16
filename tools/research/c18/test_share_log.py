"""Native file sharing fixture for the live evidence reader."""
import ctypes as c
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import time

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'c16'))
from collect import fresh, _windows_log_api, LIMIT

def main():
    with TemporaryDirectory() as tmp:
        log=Path(tmp)/'LDGFF7Stage.log'
        data=b'LDGF_C18_SEND synthetic\n'
        log.write_bytes(data)
        if os.name=='nt':
            k=_windows_log_api()
            hold=k.CreateFileW(str(log),0x10000,7,None,3,0x80,None) # DELETE access, no deletion
            assert hold!=c.c_void_p(-1).value,c.get_last_error()
            try:
                try:
                    with log.open('rb') as f:f.read()
                except OSError:
                    pass
                else:
                    raise AssertionError('old reader did not reproduce the share refusal')
                assert fresh(log,0)==data
            finally:
                k.CloseHandle(hold)
            deny=k.CreateFileW(str(log),0x40000000,2,None,3,0x80,None)
            assert deny!=c.c_void_p(-1).value,c.get_last_error()
            try:
                try:fresh(log,0)
                except OSError as err:assert err.winerror==32,err
                else:raise AssertionError('denied read misreported')
            finally:k.CloseHandle(deny)
        assert fresh(log,time.time_ns()+10**9)==b''
        log.write_bytes(b'x'*(LIMIT+1))
        assert len(fresh(log,0))==LIMIT
        assert fresh(log.with_name('missing.log'),0)==b''
        print('PASS live log receipt and freshness, missing path and size controls')

if __name__=='__main__':
    main()
