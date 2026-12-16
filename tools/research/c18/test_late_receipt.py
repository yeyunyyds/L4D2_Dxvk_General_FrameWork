"""Run the packaged reducer's poll loop with controlled receive visibility."""
import json
from types import SimpleNamespace
from unittest.mock import patch
import summary as module
from test_summary import expected, nonce, sample

def poll(*observations, times):
    args=SimpleNamespace(game_pid=11,game_ft=116444736000000100,
                         start_ft=116444736000000000)
    with patch.dict(module.os.environ,{'LDGF_C18_LAUNCH':nonce}), \
         patch.object(module.Path,'read_text',return_value=json.dumps({'build':'synthetic','expected':expected})), \
         patch.object(module,'check_expected',return_value={}), \
         patch.object(module,'observe_once',side_effect=observations) as read, \
         patch.object(module.time,'monotonic',side_effect=times), \
         patch.object(module.time,'sleep',return_value=None):
        result=module.run(args)
        assert read.call_count==len(observations), result
    return result

def main():
    sent=dict(sample('type8_submit','00000000'),window=True)
    arrived=dict(sample('type8_submit','00000000',receive=True),window=True)
    assert sent['state']=='sent_no_host_receipt' and sent['host_received'] is False
    assert arrived['host_received'] is True
    after=poll(sent,arrived,times=[0,1])
    assert after['observations']==2 and after['end']=='observed'
    assert after['state']=='sent_received' and after['host_received'] is True
    assert after['retained_evidence']['paired']['poll']==2
    missing=poll(sent,sent,times=[0,1,121])
    assert missing['observations']==2 and missing['end']=='timeout'
    assert missing['state']=='sent_no_host_receipt'
    failed=poll(dict(sample(),window=True),times=[0])
    assert failed['observations']==1 and failed['end']=='observed'
    assert failed['state']=='activate_failed'
    immediate=poll(arrived,times=[0])
    assert immediate['observations']==1 and immediate['end']=='observed'
    print('PASS delayed Host receipt, bounded no-receipt, failure and immediate controls')

if __name__=='__main__':
    main()
