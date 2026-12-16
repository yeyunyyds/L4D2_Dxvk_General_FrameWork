"""Offline assembly contract using the exact C16 ZIP and dummy replacements."""
import hashlib
import io
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import zipfile

from assemble import MODULE, assemble


def entries(path):
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        assert len(z.namelist()) == len(set(z.namelist()))
        return {name: z.read(name) for name in z.namelist()}


def main(base):
    old = entries(base)
    manifest = 'bin/LDGF-C18/build.json'
    collector = 'bin/LDGF-C18/C18Summary.exe'
    launcher = 'bin/Start-C16.cmd'
    with TemporaryDirectory() as tmp:
        root = Path(tmp)
        placeholders = {MODULE['f7']: b'fixture f7',
                        MODULE['host']: b'fixture host',
                        collector: b'fixture companion'}
        inputs = [root / name for name in ('f7.dll', 'host.dll', 'summary.exe')]
        for p, data in zip(inputs, placeholders.values()):
            p.write_bytes(data)
        out = root / 'c18.zip'
        tag = 'a' * 40
        assemble(base, *inputs, tag, out)
        packed = entries(out)
        assert set(packed) == set(old) | {collector, manifest}
        assert all(name.startswith('bin/') for name in packed)
        for name in old.keys() - (set(placeholders) | {launcher}):
            assert old[name] == packed[name], name
        assert all(packed[name] == data for name, data in placeholders.items())
        cmd = packed[launcher].decode('ascii')
        assert cmd.count('LDGF_C18_LAUNCH=') == 1
        assert cmd.count('C18Summary.exe') == 1
        assert cmd.index('LDGF_C18_LAUNCH=') < cmd.index("Start-Process '.\\left4dead2.exe'")
        assert cmd.index("Start-Process '.\\left4dead2.exe'") < cmd.index('C18Summary.exe')
        assert " -ArgumentList @('-vulkan','-insecure','-windowed')" in cmd
        assert cmd.index("root_d3d9_present") < cmd.index("Start-Process '.\\left4dead2.exe'")
        meta = json.loads(packed[manifest])
        assert meta == {'build': tag, 'expected': {
            name: hashlib.sha256(data).hexdigest()
            for name, data in packed.items() if name != manifest}}
        # Keep the exact launcher, but alter one runtime payload, add a duplicate,
        # or add an out-of-bin file. None may create an output.
        for case in ('changed-dll', 'duplicate', 'extra-root'):
            wrong = io.BytesIO()
            with zipfile.ZipFile(wrong, 'w') as z:
                for name, data in old.items():
                    z.writestr(name, b'wrong runtime' if case == 'changed-dll'
                              and name.endswith('d3d9vk_x64.dll') else data)
                if case == 'duplicate':
                    import warnings
                    with warnings.catch_warnings():
                        warnings.simplefilter('ignore', UserWarning)
                        z.writestr(launcher, old[launcher])
                if case == 'extra-root':
                    z.writestr('not-bin.txt', b'unexpected')
            path = root / 'wrong.zip'
            path.write_bytes(wrong.getvalue())
            bad = root / 'bad.zip'
            try:
                assemble(path, *inputs, tag, bad)
            except ValueError as exc:
                assert 'pinned C16 pure-bin archive' in str(exc)
                assert not bad.exists()
            else:
                raise AssertionError(case)
    print('PASS exact pure-bin assembly and three wrong-base controls (dummy PE payloads)')


if __name__ == '__main__':
    main(Path(sys.argv[1]))
