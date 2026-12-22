from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile, ZIP_DEFLATED
base=Path('raw-base/downloads/LDGF-C25-bin.zip')
assert sha256(base.read_bytes()).hexdigest()=='aedf8d210e85a6119025c51871ce1a84c6c0cf25ce5ee8c5953639402068381b'
mods={'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll':Path('build/c03-integrated-x64/Release/LDBHostExtension.dll').read_bytes()}
for key,data in mods.items():
    assert b'LDGF_C19_START' in data and b'LDGF_C24_TILE' in data and b'LDGF_C26_MODEL' in data
    print(key,'SHA256',sha256(data).hexdigest())
out='LDGF-C26-bin.zip'
with ZipFile(base) as old:
    with ZipFile(out,'x',ZIP_DEFLATED) as z:
        for n in old.namelist():
            z.writestr(n,mods.get(n,old.read(n)))
    with ZipFile(out) as new:
        assert new.namelist()==old.namelist()
        assert {n for n in new.namelist() if new.read(n)!=old.read(n)}==set(mods)
print('ZIP SHA256',sha256(Path(out).read_bytes()).hexdigest())
