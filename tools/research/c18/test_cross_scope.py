"""No-game regression and fixed S handoff, using the collector's real reducer."""
from copy import deepcopy
import json
from pathlib import Path
from summary import retain_verified
from test_summary import sample,log,nonce,ids,expected,summarize

def fold(*observations):
    retained={}
    for poll,obs in enumerate(observations,1):
        retain_verified(retained,obs,poll)
    return dict(observations[-1],observations=len(observations),retained_evidence=retained)

def main():
    local=sample(host_id='f'*32)
    paired=sample('type8_submit','00000000',True)
    last=summarize(nonce,{'f7':log('f7').encode(),'host':b''},expected,
                   {'f7':ids['f7']},{},'timeout','synthetic')
    result=fold(local,paired,last)
    history=result['retained_evidence']
    assert result['linked'] is False and result['first'] is None and result['host_received'] is None
    assert history['conflicting_first'] and history['paired']['host_received']
    assert history['conflicts']['first']['earlier']['receipt']['stage']=='activate'
    changed=sample()
    changed['first_failure']=dict(changed['first_failure'],hr='80004002')
    assert fold(local,changed)['retained_evidence']['conflicting_first_failure']
    assert 'conflicting_first' not in fold(local,changed)['retained_evidence']
    for obs in (sample('type8_submit','00000000'),sample('type8_submit','00000000',host_id='f'*32)):
        assert 'conflicts' not in fold(obs,paired)['retained_evidence']
    for key,value in [('pid',77),('created_ft','9999'),('module_sha256','a'*64),
                      ('build_match',False),('module_sha256',None)]:
        other=deepcopy(paired)
        other['endpoints']['f7'][key]=value
        assert 'conflicts' not in fold(local,other)['retained_evidence']
    other=deepcopy(paired)
    other['launch']=other['endpoints']['f7']['launch']='5'*32
    assert 'conflicts' not in fold(local,other)['retained_evidence']
    partial=deepcopy(local)
    partial['producer_only']['first_failure']=None
    partial['producer_only']['first']['hr']=None
    assert 'conflicts' not in fold(partial,changed)['retained_evidence']
    # A differing serial cannot turn a truncated HRESULT into a conflict.
    for kind in ('first','first_failure'):
        known=deepcopy(sample())
        for missing in (True,False):
            incomplete=deepcopy(known)
            incomplete[kind]['serial']='10'
            if missing:
                incomplete[kind].pop('hr')
            else:
                incomplete[kind]['hr']='not-a-code'
            kept=fold(known,incomplete)['retained_evidence']
            assert 'conflicting_'+kind not in kept
            assert kept['paired'][kind]==incomplete[kind]
        different=deepcopy(known)
        different[kind]['serial']='10'
        assert fold(known,different)['retained_evidence']['conflicting_'+kind]
        same=deepcopy(known)
        same[kind]['hr']=same[kind]['hr'].upper()
        assert 'conflicting_'+kind not in fold(known,same)['retained_evidence']
    # A complete exception receipt explicitly records that no HRESULT returned.
    exception=deepcopy(sample())
    exception['first'].update(stage='exception',returned='0',hr=None)
    assert fold(sample(),exception)['retained_evidence']['conflicting_first']
    return result

if __name__=='__main__':
    sample_path=Path(__file__).with_name('cross_scope_sample.json')
    assert json.loads(sample_path.read_text())==main()
    print('PASS cross-scope conflict, first_failure, late RX, missing evidence, other identity/build')
