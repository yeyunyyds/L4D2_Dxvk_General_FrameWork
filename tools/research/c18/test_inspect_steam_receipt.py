import json
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
from inspect_steam_receipt import classify, read_packet, MODULE, CLIENT

a,b='a'*64,'b'*64
nonce='1'*32
manifest={'expected':{CLIENT:a,MODULE['f7']:b}}
log=(f'LDGF_C18_START role=f7 launch={nonce} pid=33 created_ft=42 module_sha256={b}\n'
     f'LDGF_C18_SEND launch={nonce} kind=first stage=query_interface returned=1 hr=80004002 epoch=3 serial=2 attempted=1 sent=0 failed=1\n').encode()
root=dict(name='d3d9.dll',location='game_root',backing_file_sha256='c'*64)
client=dict(name='dxvk_d3d9.dll',location='game_bin',backing_file_sha256=a)
route=dict(state='game_identity_verified',game_pid=33,game_created_ft='42',modules_state='observed',
           modules=[root,client],flags_state='observed',flags={'vulkan':True})

def status(**changes):
    return dict(format='ldgf-manual-v1',steam_route=dict(route,**changes))

def main():
    r=classify(status(),manifest,log)
    assert r['current_f7_verified'] and r['first']['hr']=='80004002' and r['vulkan']
    assert r['client']=='matching_file_loaded' and r['game_root_d3d9_loaded'] and r['query_owner'] is None
    for update in (dict(game_pid=44),dict(game_created_ft='43')):
        assert not classify(status(**update),manifest,log)['current_f7_verified']
    assert not classify(status(),manifest,log.replace(b.encode(),a.encode()))['current_f7_verified']
    assert classify(status(modules=[root]),manifest,log)['client']=='not_listed'
    assert classify(status(modules_state='query_error'),manifest,log)['client']=='unknown'
    assert classify(status(modules=[dict(client,backing_file_sha256=b)]),manifest,log)['client']=='different_file_loaded'
    assert classify(status(state='game_not_found'),manifest,log)['first'] is None
    with TemporaryDirectory() as tmp:
        folder=Path(tmp);zpath=folder/'manual.zip';mpath=folder/'build.json'
        mpath.write_text(json.dumps(manifest))
        with ZipFile(zpath,'w') as z:
            z.writestr('manual-status.json',json.dumps(status()))
            z.writestr('LDGFF7Stage.log',log)
        assert read_packet(zpath,mpath)==r
        with ZipFile(zpath,'w') as z:z.writestr('manual-status.json',b'x'*32769)
        try:read_packet(zpath,mpath)
        except ValueError:pass
        else:raise AssertionError('oversized metadata admitted')
    print('PASS Steam route intake; provider presence distinct from device owner, stale F7 refused')

if __name__=='__main__':
    main()
