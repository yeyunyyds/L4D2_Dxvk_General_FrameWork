from test_summary import log, nonce, ids, expected
from summary import summarize

def main():
    row=f'LDGF_C18_SEND launch={nonce} kind=first stage=query_interface returned=1 hr=80004002 epoch=1 serial=1 attempted=1 sent=0 failed=1\n'
    host=log('host').encode()
    def check(scope):
        f=log('f7').strip()+scope+'\n'+row
        return summarize(nonce,{'f7':f.encode(),'host':host},expected,ids,{},'timeout','synthetic')
    for scope in ('',' launch_scope=shared_env'):
        assert check(scope)['linked']
    for scope in (' launch_scope=steam_f7_only',' launch_scope=unrecognized'):
        report=check(scope)
        assert not report['linked'] and report['host_received'] is None,report
        assert report['producer_only']['first']['hr']=='80004002'
    print('PASS Steam-local receipt can never qualify a paired Host result')

if __name__=='__main__':
    main()
