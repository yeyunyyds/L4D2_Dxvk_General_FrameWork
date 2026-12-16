from summary import summarize, retain_verified
from test_summary import log, ids, nonce, expected

f=log('f7')+f'LDGF_C18_SEND launch={nonce} kind=first stage=query_interface returned=1 hr=80004002 epoch=1 serial=9 attempted=1 sent=0 failed=1\n'
owner=(f'LDGF_C18_QUERY_OWNER launch={nonce} epoch=1 serial=9 slot=IUnknown_QueryInterface '
       'owner_status=image module_base_name=dxvk_d3d9.dll backing_file_sha256='+'a'*64+' downstream_unknown=1\n')

def obs(line=owner,host=b'',identity=ids,source=f):
    return summarize(nonce,{'f7':(source+line).encode(),'host':host},expected,identity,{},'timeout','synthetic')

def main():
    paired=obs(host=log('host').encode())
    assert paired['linked'] and paired['query_owner']['module']=='dxvk_d3d9.dll'
    assert paired['query_owner']['downstream_unknown'] is True
    alone=obs()
    assert not alone['linked'] and 'query_owner' not in alone
    assert alone['producer_only']['query_owner']==paired['query_owner']
    for line in (owner*2, owner.replace(nonce,'c'*32),owner.replace('serial=9','serial=8'),
                 owner.replace('epoch=1','epoch=2'),owner.replace('downstream_unknown=1','downstream_unknown=0'),
                 owner.replace('module_base_name=dxvk_d3d9.dll','module_base_name=C:/bad.dll'),
                 owner.replace('a'*64,'badsha')):
        assert 'query_owner' not in obs(line)['producer_only']
    assert 'producer_only' not in obs(identity={'f7':(11,9999)})
    assert 'query_owner' not in obs(source=f.replace('hr=80004002','hr='))['producer_only']
    unavailable=owner.replace('owner_status=image','owner_status=non_image').replace('dxvk_d3d9.dll','unknown').replace('a'*64,'unknown')
    assert obs(unavailable)['producer_only']['query_owner']['module'] is None
    retained={}
    retain_verified(retained,alone,1)
    retain_verified(retained,obs(''),2)
    assert retained['producer_only']['query_owner']==paired['query_owner']
    print('PASS exact owner correlation, ambiguous/stale fields rejected, retained witness and downstream unknown')

if __name__=='__main__':
    main()
