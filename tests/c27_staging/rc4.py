# SPDX-License-Identifier: MIT
"""Isolated C27 CI staging. No game installation, no previous Bridge binaries."""
import hashlib, json, shutil, sys, zipfile
from pathlib import Path

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def digest(data):
    return hashlib.sha256(data).hexdigest()

lock = json.loads(Path('integration/ldb/c27-rc4.lock.json').read_text())
archive = Path('inputs') / ('l4d2-bridge-v' + lock['version'] + '.zip')
require(digest(archive.read_bytes()) == lock['sha256'], 'RC4 archive mismatch')
with zipfile.ZipFile(archive) as z:
    info = json.loads(z.read('bridge-BUILD-INFO.json'))
    for key in ('version', 'runs', 'dxvk'):
        require(info[key] == lock[key], 'RC4 provenance ' + key)
    require(info['source'] == lock['commit'], 'wrong source')
    for file, sha in info['sha256'].items():
        require(digest(z.read(file)) == sha, file)
    for file, sha in lock['files'].items():
        require(digest(z.read(file)) == sha, file)
        if file.endswith('.exe') or file=='bin/dxvk_d3d9.dll':
            blob=z.read(file)
            require(any(lock['bridge_version'].encode(enc) in blob for enc in ('ascii','utf-16-le')), 'BRIDGE_VERSION mismatch '+file)
    for header in ('host_extension_api.h', 'host_extension_client_api.h'):
        require(z.read('plugins/host/' + header) == (Path('integration/host_extension') / header).read_bytes().replace(b'\r\n',b'\n'), header)
    prefix = 'bin/.l4d2bridge/'
    config = z.read(prefix+'bridge.conf')
    for line in (b'server.plugins = False', b'client.testX86Server = False',
                 b'forceX64Server = True', b'client.m125Raw = False'):
        require(config.splitlines().count(line)==1, 'RC4 config '+repr(line))
    print('RC4_BASE_PASS', lock['commit'], 'paired_binaries=5 public_headers=2')
    if sys.argv[1:] == ['--verify']:
        sys.exit(0)
    if sys.argv[1:]==['--ipc']:
        for mode in ('paired','system'):
            root=Path('build/ipc')/mode
            for file in lock['files']:
                dest=root/file
                dest.parent.mkdir(parents=True,exist_ok=True)
                dest.write_bytes(z.read(file))
            host=root/prefix
            cfg=config.replace(b'server.plugins = False',b'server.plugins = True')
            require(cfg.count(b'client.targetProcess = left4dead2.exe')==1,'target selector')
            cfg=cfg.replace(b'client.targetProcess = left4dead2.exe',b'client.targetProcess = ipc.exe')
            if mode=='system':
                require(cfg.count(b'server.useVanillaDxvk = True')==1,'backend selector')
                cfg=cfg.replace(b'server.useVanillaDxvk = True',b'server.useVanillaDxvk = False')
            (host/'bridge.conf').write_bytes(cfg)
            plugins=host/'HostPlugins'
            plugins.mkdir()
            shutil.copyfile('build/join/LDBHostExtension.dll',plugins/'LDBHostExtension.dll')
            (plugins/'hostplugin.ini').write_text('[LDGF]\nF7StageProbe=1\nF7ContinuousWire=1\n',encoding='ascii')
            shutil.copyfile('build/ipc.exe',root/'ipc.exe')
        sys.exit(0)
    require(sys.argv[1:]==['--stage'], 'unknown mode')
    for mode in ('enabled','disabled','missing'):
        root = Path('build/rc4')/mode
        for file in lock['files']:
            path = root/file
            path.parent.mkdir(parents=True,exist_ok=True)
            path.write_bytes(z.read(file))
        host = root/prefix
        # The real client supplies the Meson BRIDGE_VERSION, not the release label.
        (host/'rc4-build-id.txt').write_text(lock['bridge_version'],encoding='ascii')
        (host/'bridge.conf').write_bytes(config if mode=='disabled' else
            config.replace(b'server.plugins = False',b'server.plugins = True'))
        shutil.copyfile('build/RC4Process.exe', host/'RC4Process.exe')
        if mode=='missing':
            continue
        plugins=host/'HostPlugins'
        layer=plugins/'C27Layer'
        layer.mkdir(parents=True)
        shutil.copyfile('build/join/LDBHostExtension.dll',plugins/'LDBHostExtension.dll')
        for file in ('AsteriaFrameGenerationLayer64.dll','c27.json'):
            shutil.copyfile(Path('build/join')/file,layer/file)
        ini=Path('tests/c27_staging/hostplugin.ini').read_text().rstrip()
        (plugins/'hostplugin.ini').write_text(ini+'\nC27LayerAuto=1\n',encoding='ascii')
