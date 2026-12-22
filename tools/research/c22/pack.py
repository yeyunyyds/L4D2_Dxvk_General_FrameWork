from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile, ZIP_DEFLATED
base=Path('raw-base/downloads/LDGF-C23-bin.zip')
assert sha256(base.read_bytes()).hexdigest()=='0891b3a0b3b091c1860b0296e4c27281579b358094db910633d6cc56b1e7c05e'
mods={'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll':Path('build/c03-integrated-x64/Release/LDBHostExtension.dll').read_bytes()}
for key,data in mods.items():
    assert b'LDGF_C19_START' in data and (b'LDGF_C24_TILE' if 'HostPlugins' in key else b'LDGF_C22_PROBES') in data
    print(key,'SHA256',sha256(data).hexdigest())
out='LDGF-C24-bin.zip'
with ZipFile(base) as old:
    with ZipFile(out,'x',ZIP_DEFLATED) as z:
        for n in old.namelist():
            z.writestr(n,mods.get(n,old.read(n)))
    with ZipFile(out) as new:
        assert new.namelist()==old.namelist()
        assert {n for n in new.namelist() if new.read(n)!=old.read(n)}==set(mods)
print('ZIP SHA256',sha256(Path(out).read_bytes()).hexdigest())
