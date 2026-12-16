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
def test_producer_only():
    # A mismatched/absent Host must not hide an authenticated local HRESULT.
    mixed=sample(host_id='f'*32)
    assert not mixed['linked'] and mixed['state']=='unassociated'
    assert mixed['first'] is None and mixed['host_received'] is None
    assert mixed['producer_only']['first']['hr']=='80004005'
    assert mixed['producer_only']['state']=='activate_failed'
    f=(log('f7')+f'LDGF_C18_SEND launch={nonce} kind=first stage=activate returned=1 hr=80004002 epoch=1 serial=1 attempted=1 sent=0 failed=1\n').encode()
    def run(data=f,identities=ids,host=b''):
        return summarize(nonce,{'f7':data,'host':host},expected,identities,{},'timeout','synthetic')
    missing=run()
    assert missing['producer_only']['first']['hr']=='80004002'
    assert missing['first'] is None and missing['host_received'] is None
    assert 'producer_only' not in run(identities={'f7':(11,9999)}) # PID reuse
    assert 'producer_only' not in run(data=f.replace(nonce.encode(),b'f'*32)) # wrong launch
    success=run(data=f.replace(b'stage=activate returned=1 hr=80004002',b'stage=type8_submit returned=1 hr=00000000'))
    assert success['producer_only']['state']=='sent_host_unknown'
    assert success['host_received'] is None
    unknown=run(data=f.replace(b'returned=1 hr=80004002',b'returned=0 hr=00000000').replace(b'stage=activate',b'stage=exception'))
    assert unknown['producer_only']['first']['hr'] is None
    invalid=run(data=f.replace(b'attempted=1',b'attempted=invalid').replace(b'hr=80004002',b'hr=bad'))
    assert invalid['producer_only']['counts'] is None and invalid['producer_only']['first'] is None
    wrong=f.replace(b'kind=first',b'kind=first').replace(nonce.encode(),b'f'*32)
    assert run(data=f.splitlines()[0]+b'\n'+wrong.splitlines()[1]+b'\n')['producer_only']['first'] is None


def test_probe_isolation():
    import subprocess
    from unittest.mock import patch
    import summary as module
    root=Path('.')
    f=(log('f7')+f'LDGF_C18_SEND launch={nonce} kind=first stage=activate returned=1 hr=80004002 epoch=1 serial=1 attempted=1 sent=0 failed=1\n').encode()
    def observe():
        return module.observe_once(root,nonce,expected,ids['f7'],{},1,'timeout')
    def read(path,start):
        if path==root/module.F7LOG:return f
        raise PermissionError('test only')
    with patch.object(module,'host_rows',side_effect=subprocess.TimeoutExpired('test',1)), patch.object(module,'fresh',side_effect=read):
        r=observe()
        assert r['host_probe']=='probe_error' and r['log_reads']['host']=='read_error'
        assert not r['linked'] and r['producer_only']['first']['hr']=='80004002'
    # An old Host file must not associate after the process disappears.
    def both(path,start):
        return f if path==root/module.F7LOG else log('host').encode()
    with patch.object(module,'probe_host',side_effect=[(ids['host'],'observed'),(None,'no_unique_host')]), patch.object(module,'fresh',side_effect=both):
        assert observe()['linked']
        r=observe()
        assert not r['linked'] and r['host_probe']=='no_unique_host'
        assert r['producer_only']['first']['hr']=='80004002'
    with patch.object(module,'host_candidate',return_value=((22,0),'candidate')), patch.object(module,'host_rows',return_value=[]), patch.object(module.subprocess,'run',return_value=subprocess.CompletedProcess([],1,stdout='5678')):
        assert module.probe_host(root,1)==(None,'instance_unavailable')


def test_paired_validation():
    base=(log('f7')+f'LDGF_C18_SEND launch={nonce} kind=first stage=activate returned=1 hr=80004002 epoch=1 serial=1 attempted=1 sent=0 failed=1\n').encode()
    h=log('host').encode()
    def check(data=base,host=h,identity=ids):
        return summarize(nonce,{'f7':data,'host':host},expected,identity,{},'timeout','synthetic')
    good=check()
    assert good['linked'] and good['first']['hr']=='80004002'
    for suffix in (b' attempted=broken sent=0 failed=1',b' attempted=1 sent=0',
                   b' attempted=18446744073709551616 sent=0 failed=1'):
        r=check(base+b'LDGF_F7_INTERNAL_STATS'+suffix+b'\n')
        assert r['linked'] and r['first']['hr']=='80004002' and r['counts'] is None
    for invalid in (base.replace(b'hr=80004002',b'hr=broken'),
                    base.replace(b'epoch=1 ',b'epoch=4294967296 '),
                    base.replace(b'serial=1 ',b'serial=18446744073709551616 '),
                    base.replace(b'stage=activate',b'stage=unexpected'),
                    base.replace(b'returned=1',b'returned=bad')):
        paired=check(invalid)
        unpaired=check(invalid,b'')['producer_only']
        assert paired['first'] is None and unpaired['first'] is None
        assert paired['state']==unpaired['state']=='no_first_receipt'
    assert check(base.replace(b'hr=80004002',b'hr=8000400A'))['first']['hr']=='8000400a'
    assert check(base.replace(b'pid=11',b'pid='+b'9'*5000))['linked'] is False
    assert check(base.replace(b'created_ft=1234',b'created_ft='+b'9'*5000))['linked'] is False
    for logs in ({},{'f7':base},{'host':h}):
        r=summarize(nonce,logs,expected,ids,{},'timeout','synthetic')
        assert not r['linked'] and r['state']=='unassociated'
        assert set(r['endpoints'])=={'f7','host'}
    partial=check(base.replace(b'attempted=1',b'attempted='))
    assert partial['linked'] and partial['first']['hr']=='80004002' and partial['counts'] is None


def test_retained_across_polls():
    from types import SimpleNamespace
    from unittest.mock import patch
    import summary as module
    send=f'LDGF_C18_SEND launch={nonce} kind=first stage=activate returned=1 hr=80004002 epoch=1 serial=1 attempted=1 sent=0 failed=1\n'
    source=(log('f7')+send).encode()
    paired=summarize(nonce,{'f7':source,'host':log('host').encode()},
                     expected,ids,{},'timeout','synthetic')
    missing=summarize(nonce,{'f7':b'','host':b''},
                      expected,{'f7':ids['f7']},{},'timeout','synthetic')
    unpaired=summarize(nonce,{'f7':source,'host':b''},
                       expected,{'f7':ids['f7']},{},'timeout','synthetic')
    retained={}
    module.retain_verified(retained,paired,1)
    module.retain_verified(retained,missing,2)
    assert retained['paired']['first']['hr']=='80004002'
    assert retained['paired']['host_instance']['pid']==22
    assert retained['paired']['poll']==1
    assert 'producer_only' not in retained
    module.retain_verified(retained,unpaired,3)
    assert retained['paired']['poll']==1
    assert retained['producer_only']['first']['hr']=='80004002'
    assert retained['producer_only']['host_received'] is None
    assert 'host_instance' not in retained['producer_only']
    assert not missing['linked'] and missing['first'] is None

    # Genuine later Type8 receipt is strictly stronger than an earlier
    # local send; a subsequent Host disappearance cannot revoke it.
    sent=source.replace(b'stage=activate',b'stage=type8_submit').replace(b'80004002',b'00000000')
    paired_sent=summarize(nonce,{'f7':sent,'host':log('host').encode()},
                          expected,ids,{},'timeout','synthetic')
    received=summarize(nonce,{'f7':sent,'host':(log('host')+
        f'LDGF_C18_RX launch={nonce} epoch=1 serial=1 uid=10\n').encode()},
        expected,ids,{},'timeout','synthetic')
    receipts={}
    module.retain_verified(receipts,paired_sent,1)
    module.retain_verified(receipts,received,2)
    module.retain_verified(receipts,missing,3)
    assert receipts['paired']['state']=='sent_received'
    assert receipts['paired']['host_received'] is True
    assert receipts['paired']['poll']==2
    assert 'host_instance' not in unpaired.get('producer_only',{})
    # Conflicting authenticated first records must be explicitly flagged.
    changed=summarize(nonce,{'f7':source.replace(b'80004002',b'80004005'),
                             'host':log('host').encode()},expected,ids,{},'timeout','synthetic')
    module.retain_verified(retained,changed,4)
    assert retained['conflicting_first'] is True
    invalid=summarize(nonce,{'f7':source.replace(nonce.encode(),b'0'*32),
                              'host':log('host').encode()},expected,ids,{},'timeout','synthetic')
    no_claim={}
    module.retain_verified(no_claim,invalid,1)
    assert no_claim=={}

    # End-to-end bounded run: two observations, final probe/read failure.
    # Final state must remain unassociated, historical evidence separate.
    launch_args=SimpleNamespace(game_pid=11,game_ft=116444736000000100,
                                 start_ft=116444736000000000)
    meta={'build':'synthetic','expected':expected}
    with patch.dict(module.os.environ,{'LDGF_C18_LAUNCH':nonce}), \
         patch.object(module.Path,'read_text',return_value=json.dumps(meta)), \
         patch.object(module,'check_expected',return_value={}), \
         patch.object(module,'observe_once',side_effect=[paired,missing]) as probe, \
         patch.object(module.time,'monotonic',side_effect=[0,1,121]), \
         patch.object(module.time,'sleep',return_value=None):
        final=module.run(launch_args)
    assert probe.call_count==2
    assert final['end']=='timeout' and final['observations']==2
    assert final['linked'] is False and final['state']=='unassociated'
    assert final['retained_evidence']['paired']['first']['hr']=='80004002'
    assert final['retained_evidence']['paired']['poll']==1




if __name__=='__main__':
    test_retained_across_polls()
    test_paired_validation()
    test_probe_isolation()
    test_producer_only()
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
