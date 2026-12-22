from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile, ZIP_DEFLATED
base=Path('raw-base/downloads/LDGF-C20-bin.zip')
assert sha256(base.read_bytes()).hexdigest()=='8c0768c30100b84b9fdc8ba978c859cd2c317ec3e493cf9bf61d014a057c1626'
key='bin/neko/plugins/LDGFF7Stage.dll'
dll=Path('build/f7/Release/LDGFF7Stage.dll').read_bytes()
assert all(s in dll for s in (b'LDGF_C20_DRAW',b'LDGF_C20_EXAMPLE',b'LDGF_C19_START',b'LDGF_C21_ID',b'LDGF_C21_OWNER'))
print('F7 SHA256',sha256(dll).hexdigest())
out='LDGF-C21-bin.zip'
with ZipFile(base) as old:
    with ZipFile(out,'x',ZIP_DEFLATED) as z:
        for n in old.namelist():
            z.writestr(n,dll if n==key else old.read(n))
    with ZipFile(out) as new:
        assert new.namelist()==old.namelist()
        assert [n for n in new.namelist() if new.read(n)!=old.read(n)]==[key]
print('ZIP SHA256',sha256(Path(out).read_bytes()).hexdigest())
