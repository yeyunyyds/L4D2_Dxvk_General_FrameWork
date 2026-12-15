import json
from pathlib import Path
from summary import MODULE,summarize
nonce='0123456789abcdef0123456789abcdef'
ids={'f7':(11,1234),'host':(22,5678)}
expected={p:str(i+1)*64 for i,p in enumerate(MODULE.values())}
def log(role):
    pid,ft=ids[role]
    return f'LDGF_C18_START role={role} launch={nonce} pid={pid} created_ft={ft} module_sha256={expected[MODULE[role]]}\n'
def sample(stage='activate',hr='80004005',receive=False,host_id=nonce):
    f=log('f7')+'LDGF_F7_CONTINUOUS_PRODUCER enabled=1\nLDGF_F7_PREHUD_CONFIG enabled=1\n'
    sent=int(hr=='00000000')
    row=f' stage={stage} returned=1 hr={hr} epoch=3 serial=9 attempted=4 sent={sent} failed={4-sent}\n'
    f+=f'LDGF_C18_SEND launch={nonce} kind=first'+row
    if not sent:f+=f'LDGF_C18_SEND launch={nonce} kind=first_failure'+row
    h=log('host').replace(nonce,host_id)
    for tag in ('LDGF_F7_CONTINUOUS_CONFIG','LDGF_F7_ASYNC_GPU_CONFIG','LDGF_C03_PREHUD_CONFIG','LDGF_C03_DISPLAY_RESIDUAL_CONFIG'):
        h+=tag+' enabled=1\n'
    if receive:h+=f'LDGF_C18_RX launch={nonce} epoch=3 serial=9 uid=10\n'
    return summarize(nonce,{'f7':f.encode(),'host':h.encode()},expected,ids,
                     {p:'ok' for p in MODULE.values()},'timeout','synthetic')
if __name__=='__main__':
    r=sample()
    assert r['linked'] and not r['window'] and r['state']=='activate_failed'
    assert r['first_failure']['hr']=='80004005'
    assert sample('type8_submit','00000000')['state']=='sent_no_host_receipt'
    assert sample('type8_submit','00000000',True)['state']=='sent_received'
    assert sample(host_id='f'*32)['state']=='unassociated'
    fixture=Path(__file__).with_name('sample.json')
    if not fixture.exists():fixture.write_text(json.dumps(r,indent=2)+'\n')
    assert json.loads(fixture.read_text())==r
    print('PASS C18 startup, original activation HRESULT, matched/missing receiver, mixed launch, no window')
