import hashlib
import struct
from bind_capture import bind

def main():
    launch='1'*32
    host=dict(launch=launch,pid=42,created_ft='116444736000000000',
              instance_verified=True,build_match=True)
    r=dict(version='c18-v1',launch=launch,linked=True,endpoints={'host':host})
    raw=bytearray(1136)
    struct.pack_into('<I',raw,32,1)
    rec=dict(version='c18-c16-capture-v1',launch=launch,host_pid=42,
             host_created_ft=host['created_ft'],sha256=hashlib.sha256(raw).hexdigest(),
             size=1136,rows=1)
    assert bind(r,rec,raw)['same_capture_session']
    assert not bind(r,rec,raw)['pixels_verified']
    for k,val in [('host_pid',44),('host_created_ft','2'),('launch','2'*32),('rows',2)]:
        result=bind(r,dict(rec,**{k:val}),raw)
        assert not result['same_capture_session'], (k,result)
    assert not bind(r,rec,raw+b'0')['same_capture_session']
    raw[-1]=1
    assert not bind(r,rec,raw)['same_capture_session']
    raw[-1]=0
    for key in ('instance_verified','build_match'):
        assert not bind(dict(r,endpoints={'host':dict(host,**{key:False})}),rec,raw)['same_capture_session']
    assert not bind(dict(r,linked=False),rec,raw)['same_capture_session']
    assert not bind(r,None,raw)['same_capture_session']
    print('PASS capture binding; mismatched launch, host instance, byte hash and row count refused')

if __name__=='__main__':
    main()
