"""The live receipt must match both loaded package modules, not just two PIDs."""
from test_summary import log, nonce, ids, expected
from summary import MODULE, retain_verified, summarize

sent=(log('f7')+f'LDGF_C18_SEND launch={nonce} kind=first stage=type8_submit returned=1 hr=00000000 epoch=3 serial=9 attempted=1 sent=1 failed=0\n').encode()
received=(log('host')+f'LDGF_C18_RX launch={nonce} epoch=3 serial=9 uid=10\nLDGF_C16_WINDOW_ARM\n').encode()

def collect(f=sent,h=received):
    return summarize(nonce,{'f7':f,'host':h},expected,ids,
                     dict.fromkeys(MODULE.values(),'ok'),'timeout','synthetic')

good=collect()
assert good['linked'] and good['state']=='sent_received' and good['window']
for role in MODULE:
    orig=expected[MODULE[role]].encode()
    for other in (b'f'*64,b'-',b''):
        kwargs=dict(f=sent,h=received)
        side='f' if role=='f7' else 'h'
        kwargs[side]=kwargs[side].replace(b'module_sha256='+orig,b'module_sha256='+other)
        r=collect(**kwargs)
        assert r['endpoints'][role]['instance_verified'], role
        assert not r['endpoints'][role]['build_match'], role
        assert not r['linked'] and r['state']=='loaded_build_unverified', (role,r['state'])
        assert r['host_received'] is None and r['window'] is None, role
        retained={}
        retain_verified(retained,r,1)
        assert 'paired' not in retained
        if role=='host':
            assert r['producer_only']['first']['hr']=='00000000'
            assert retained['producer_only']['state']=='sent_host_unknown'
        else:
            assert 'producer_only' not in r and not retained
print('PASS matched pair; wrong or unknown loaded digest cannot qualify either endpoint or RX')
