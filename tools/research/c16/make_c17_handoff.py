"""Prepare and verify the C16 base for S's C17 wrapper, not a runnable C17 kit."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import zipfile

BASE_HOST = '3cbeb78a0134db3360302bb4a7c747aaecb65ccf'
BASE_ARTIFACT = 16838142583
NAME = 'LDGF-C16-PAYLOAD-FOR-C17.zip'

def sha(data):
    return hashlib.sha256(data).hexdigest()

def members(zipped):
    files = {}
    seen = set()
    for name in zipped.namelist():
        p = PurePosixPath(name)
        if (p.is_absolute() or any(s in ('', '.', '..') for s in name.split('/')) or
                ':' in name or chr(92) in name or name.casefold() in seen):
            raise ValueError('unsafe package member: ' + name)
        seen.add(name.casefold())
        files[name] = zipped.read(name)
    return files

def zip_write(dest, files):
    with zipfile.ZipFile(dest, 'x', zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(files.items()):
            z.writestr(name, data)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('base', type=Path)
    p.add_argument('out', type=Path)
    a = p.parse_args()
    embedded = a.base.read_bytes()
    with zipfile.ZipFile(a.base) as source:
        files = members(source)
    info = json.loads(files['MANIFEST.json'])
    actual = {name: sha(data) for name, data in files.items()
              if name not in ('MANIFEST.json', 'SHA256SUMS.txt')}
    if actual != info['bundled'] or info.get('host_commit') != BASE_HOST:
        raise ValueError('C16 payload or Host provenance mismatch')
    if any(info.get(k) is not False for k in ('capture_default_on','game_validated','generated_present_proven')):
        raise ValueError('not the default-off C16 research baseline')
    tools = ['tools/preflight.py','tools/export.py','tools/trace_gate.py',
             'tools/result_gate.py','tools/check.py']
    entry = {name: actual[name] for name in tools}
    profile = 'profiles/C16-capture-only.ini'
    summary = {
        'schema': 1, 'ready_for_user': False, 'one_click_executable_included': False,
        'reason': 'Waiting for S to deliver and verify the Windows C17 wrapper.',
        'original_c16_artifact_id': BASE_ARTIFACT,
        'embedded_archive': NAME, 'embedded_sha256': sha(embedded),
        'capture_build': BASE_HOST, 'f7_producer_commit': info['f7_producer_commit'],
        'bridge_commit': info['bridge_commit'], 'upstream_dxvk': info['upstream_dxvk'],
        'profile_for_isolated_test_copy_only': profile, 'profile_sha256': actual[profile],
        'tools': entry, 'payload_destinations': sorted(x for x in actual if x.startswith('payload/')),
        'acceptance': [
            'No Python installation, manual configuration, PID lookup or log copying.',
            'Windows executable validated on a clean runner with exact embedded C16 bytes.',
            'Original install untouched. Refuse aliases, overlaps and links. Recover isolated copy after interruption.',
            'Never guess process identity; confirm same launch, fresh logs and exact Host path.',
            'Report an explicit failure/partial result in a local, privacy-reviewed ZIP. Never upload automatically.',
            'No FG/Submit/Arm and no repeat game run required merely to switch package.',
        ],
    }
    guide=(
        'C17 integration input only. Do not start the game from this bundle.\n'
        'It contains the existing C16 capture payload unchanged, not the C17 executable.\n'
        'S can embed the included ZIP verbatim; use HANDOFF.json to verify checksum, Host and helper paths.\n'
        'This archive is not ready for user field testing until the one-click wrapper passes the C17 checks.\n'
    )
    a.out.parent.mkdir(parents=True, exist_ok=True)
    zip_write(a.out,{NAME:embedded, 'HANDOFF.json':(json.dumps(summary,indent=2)+'\n').encode(),
                     'NOT-FOR-FIELD-USE.txt':guide.encode()})
    with zipfile.ZipFile(a.out) as final:
        repacked=members(final)
        desc=json.loads(repacked['HANDOFF.json'])
        if (repacked[NAME] != embedded or repacked.keys() !=
                {NAME,'HANDOFF.json','NOT-FOR-FIELD-USE.txt'} or desc['ready_for_user']):
            raise ValueError('handoff verification failed')
    print('Verified exact C16 payload and offline C17 handoff; no field executable.')

if __name__=='__main__':
    main()
