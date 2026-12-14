"""Read-only C16 research kit and L4D2 fingerprint preflight. Never launches the game."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath

CLIENT_SHA = '4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d'
ENGINE_SHA = 'd451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3'
BRIDGE = '84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee'
OVERLAY = 'dae51fb199c28064dff6201b53b1d7939a0aee8f'
REQUIRED = {
    'payload/bin/dxvk_d3d9.dll',
    'payload/bin/.l4d2bridge/L4D2Bridge64.exe',
    'payload/bin/.l4d2bridge/d3d9vk_x64.dll',
    'payload/bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll',
    'payload/bin/.l4d2bridge/HostPlugins/hostplugin.ini',
    'payload/bin/neko/plugins/LDGFF7Stage.dll',
    'profiles/C16-capture-only.ini',
    'tools/export.py',
}


def sha(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def check_kit(kit):
    root = kit.resolve(strict=True)
    data = json.loads((root / 'MANIFEST.json').read_text(encoding='utf-8'))
    bundled = data['bundled']
    if (data['bridge_commit'] != BRIDGE or data['overlay_commit'] != OVERLAY or
            data['upstream_dxvk'] != '2.6.1' or data['capture_default_on'] is not False or
            not REQUIRED <= set(bundled)):
        raise ValueError('unexpected runtime or missing required components')
    for name, expected in bundled.items():
        part = PurePosixPath(name)
        if part.is_absolute() or any(x == '..' for x in part.parts) or ':' in name or '\\' in name:
            raise ValueError('unsafe manifest path')
        path = (root / part).resolve(strict=True)
        if not path.is_relative_to(root) or sha(path) != expected:
            raise ValueError('runtime hash mismatch: ' + name)


def check_game(game, stable, client_sha=CLIENT_SHA, engine_sha=ENGINE_SHA):
    game, stable = game.resolve(strict=True), stable.resolve(strict=True)
    if game == stable or game.is_relative_to(stable) or stable.is_relative_to(game):
        raise ValueError('use a separate test copy, not the stable install or a child folder')
    exe = game / 'left4dead2.exe'
    client = game / 'left4dead2/bin/client.dll'
    engine = game / 'bin/engine.dll'
    for relative in ('left4dead2.exe', 'left4dead2/bin/client.dll', 'bin/engine.dll'):
        here, original = game / relative, stable / relative
        if not here.is_file() or not here.resolve().is_relative_to(game):
            raise ValueError('missing or redirected test file: ' + relative)
        if original.is_file() and here.samefile(original):
            raise ValueError('shared/hard-linked core game file: ' + relative)
    if sha(client) != client_sha:
        raise ValueError('client.dll fingerprint mismatch: F7 will refuse to hook; do not launch this kit')
    return sha(engine) == engine_sha


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--kit', type=Path, required=True)
    p.add_argument('--game', type=Path, required=True, help='separate test copy')
    p.add_argument('--stable', type=Path, required=True, help='original installation to avoid')
    args = p.parse_args()
    try:
        check_kit(args.kit)
        engine = check_game(args.game, args.stable)
    except (ValueError, OSError, KeyError, TypeError) as exc:
        p.exit(2, f'BLOCK: {exc}\n')
    print('PASS: runtime manifest, separate test root and pinned client.dll fingerprint')
    print('engine_camera=' + ('fingerprint-match' if engine else 'fingerprint-mismatch; color-only, no camera claim'))
    print('NOT VERIFIED: actual L4N producer load, launch environment, F7 samples or generated frames')


if __name__ == '__main__':
    main()
