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
           modules=[root,client],flags_state='observed',flags={'vulkan':True},
           flags_evidence='windows_argv_tokens',module_location_evidence='exact_parent_v2')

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
    old=status()
    old['steam_route'].pop('flags_evidence')
    old['steam_route'].pop('module_location_evidence')
    historical=classify(old,manifest,log)
    assert historical['vulkan'] is None and historical['legacy_vulkan_text_match'] is True
    assert historical['client']=='matching_file_in_bin_tree'
    assert historical['module_location_scope']=='legacy_bin_tree'
    assert historical['first']['hr']=='80004002'  # coarser inventory cannot erase local evidence
    nested=classify(status(modules=[dict(client,location='game_bin_subdir')]),manifest,log)
    assert nested['nested_dxvk_d3d9_listed'] and nested['client']=='not_listed'
    unexpected=classify(status(flags_evidence='unknown',module_location_evidence='unknown'),
                        manifest,log)
    assert unexpected['vulkan'] is None and unexpected['client']=='matching_file_in_bin_tree'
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
    # Exercise the actual standalone Steam format through the ZIP entry point.
    local=log.replace(b'\n',b' launch_scope=steam_f7_only\n',1)
    def marker(digest, serial=2):
        return (f'LDGF_C18_QUERY_OWNER launch={nonce} epoch=3 serial={serial} '
                f'owner_status=image module_base_name=dxvk_d3d9.dll backing_file_sha256={digest} '
                'slot=IUnknown_QueryInterface downstream_unknown=1\n').encode()
    with TemporaryDirectory() as tmp:
        folder=Path(tmp);zpath=folder/'manual.zip';mpath=folder/'build.json'
        mpath.write_text(json.dumps(manifest))
        def packet(rows, metadata=status()):
            with ZipFile(zpath,'w') as z:
                z.writestr('manual-status.json',json.dumps(metadata))
                z.writestr('LDGFF7Stage.log',local+rows)
            return read_packet(zpath,mpath)
        for digest, match in ((a,True),('c'*64,False),('unknown',None)):
            result=packet(marker(digest))
            assert result['current_f7_verified'] and result['launch_scope']=='steam_f7_only'
            assert result['client']=='matching_file_loaded' and result['first']['hr']=='80004002'
            assert result['query_entry_client_match'] is match and result['downstream_unknown']
        for rows, meta in ((marker(a,3),status()),(marker(a)+marker(a),status()),
                           (marker(a),status(game_created_ft='43'))):
            result=packet(rows,meta)
            assert result['query_owner'] is None and result['query_entry_client_match'] is None
    print('PASS Steam route intake; provider presence distinct from device owner, stale F7 refused')

if __name__=='__main__':
    main()
