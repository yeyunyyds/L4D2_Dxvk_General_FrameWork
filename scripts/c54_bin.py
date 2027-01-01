# SPDX-License-Identifier: MIT
"""Package tested clients with unmodified exit-r1 binaries and passive manifest."""
from pathlib import Path
from hashlib import sha256
import json, zipfile, struct
root=Path('package/bin')
bridge=root/'.l4d2bridge'
plugins=bridge/'HostPlugins'
clients=root/'neko/plugins'
notices=bridge/'C54-notices'
for path in (clients,plugins,notices):
    path.mkdir(parents=True,exist_ok=True)
with zipfile.ZipFile('kit/LDB-HEV2-x64-exit-r1.zip') as kit:
    info=json.loads(kit.read('BUILD.json'))
    assert info['commit']=='17fcd68de71435a9f506f2d3fe0bfe16a99e2bf2'
    for name,digest in info['sha256'].items():
        data=kit.read(name)
        assert sha256(data).hexdigest()==digest
        if name in ('bin/dxvk_d3d9.dll','bin/.l4d2bridge/L4D2Bridge64.exe','bin/.l4d2bridge/d3d9vk_x64.dll'):
            (Path('package')/name).write_bytes(data)
        elif name.endswith('/bridge.conf'):
            assert data.count(b'server.plugins = False')==1
            (bridge/'bridge.conf').write_bytes(data.replace(b'server.plugins = False',b'server.plugins = True'))
        elif name in ('LICENSE','THIRD_PARTY.md') or name.startswith('licenses/'):
            (notices/name).parent.mkdir(parents=True,exist_ok=True)
            (notices/name).write_bytes(data)
for name in ('LDGFStudioObserver.dll','LDGFF7Stage.dll','LDGF54.dll'):
    raw=(Path('builds')/name).read_bytes()
    pe=struct.unpack_from('<I',raw,60)[0]
    host=name=='LDGF54.dll'
    assert struct.unpack_from('<H',raw,pe+4)[0]==(0x8664 if host else 0x14c)
    assert (b'LDBHostExtensionGetApiV2' if host else b'GetL4NPluginInstance') in raw
    assert b'Prepare52' not in raw and b'Update52' not in raw
    ((plugins if host else clients)/name).write_bytes(raw)
(plugins/'plugins.txt').write_bytes(b'LDGF54.dll 1179075660\r\n')
(clients/'LDGF-C18-STEAM-PIXEL.enable').write_bytes(b'C18_STEAM_PIXEL_TEST\n')
(clients/'LDGF-C50-DRAW.enable').write_bytes(b'C50_DRAW_WITNESS\n')
for filename in ('dxvk_d3d9.dll','.l4d2bridge/L4D2Bridge64.exe','.l4d2bridge/d3d9vk_x64.dll','.l4d2bridge/bridge.conf'):
    assert (root/filename).is_file()
for p in Path('.').glob('LICENSE*'):
    if p.is_file():(notices/('LDGF-'+p.name)).write_bytes(p.read_bytes())
print('C54_BIN_PASS observer=1 generated_present=0 bridge_rebuilt=0')
