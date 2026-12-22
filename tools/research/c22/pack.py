from pathlib import Path
from hashlib import sha256
from zipfile import ZipFile, ZIP_DEFLATED
base=Path('raw-base/downloads/LDGF-C21-bin.zip')
assert sha256(base.read_bytes()).hexdigest()=='6aa715b50e51ce581b96a8b4f9f41f2b8268b92d17d6ea75152ebfdee520663c'
mods={'bin/neko/plugins/LDGFF7Stage.dll':Path('build/f7/Release/LDGFF7Stage.dll').read_bytes(),
      'bin/.l4d2bridge/HostPlugins/LDBHostExtension.dll':Path('build/c03-integrated-x64/Release/LDBHostExtension.dll').read_bytes()}
for key,data in mods.items():
    assert b'LDGF_C19_START' in data and (b'LDGF_C22_HOST' if 'HostPlugins' in key else b'LDGF_C22_PROBES') in data
    print(key,'SHA256',sha256(data).hexdigest())
out='LDGF-C22-bin.zip'
with ZipFile(base) as old:
    with ZipFile(out,'x',ZIP_DEFLATED) as z:
        for n in old.namelist():
            z.writestr(n,mods.get(n,old.read(n)))
    with ZipFile(out) as new:
        assert new.namelist()==old.namelist()
        assert {n for n in new.namelist() if new.read(n)!=old.read(n)}==set(mods)
print('ZIP SHA256',sha256(Path(out).read_bytes()).hexdigest())
